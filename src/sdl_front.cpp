// SDL 1.2 front end for the GTA2 port (original code): entry point, window and framebuffer, event pump, handheld
// pad mapping, scripted input and screenshots for headless runs, frame pacing.
//
// Environment (all optional):
//   GTA2PORT_ROOT      game root: a directory holding data/ (and player/ for saves); default ./gameroot or argv[1]
//   GTA2PORT_SCREEN    window size, default 640x480 (e.g. 854x480 centres the 640x480 picture)
//   GTA2PORT_INTERNAL  internal render size, default 640x480; 320x240 renders at quarter area and scales x2
//   GTA2PORT_PERSP     1 = perspective correct texturing (default 0, affine)
//   GTA2PORT_FRAMES    exit after this many presented frames
//   GTA2PORT_FAKECLOCK <fps>: deterministic clock that advances 1/fps s per presented frame (headless tests)
//   GTA2PORT_PADKEYS   1 = the host keyboard acts as the handheld pad (run.sh sets it): arrows = D-pad, X = A, Z = B, S = X,
//                      A = Y, Q = L, W = R, E = L2, R = R2, Return = Start, Right Shift = Select. A real Esc key is ignored in
//                      this mode; Select + Start held for 15 presented frames is the quit path.
//   GTA2PORT_SCRIPT    test aid, "tick:ACTION:down|up|tap,..." (tap = down at tick, up at tick+2). ACTION = a pad button
//                      (DPAD_UP DPAD_DOWN DPAD_LEFT DPAD_RIGHT A B X Y L R L2 R2 SELECT START), or one of the game's 12 actions
//                      (FORWARD BACKWARD LEFT RIGHT ATTACK ENTER JUMP PREV NEXT SPECIAL1 SPECIAL2 SPECIAL3, via the registry key
//                      bindings), or menu keys UP DOWN LEFT_KEY RIGHT_KEY OK BACK PAUSE, or KEY_<hex DirectInput scancode>.
//                      "tick:DEV:state" prints the player state, "tick:DEV:spawncar/<model>/<dx>/<dy>/<rot>" puts a car next to
//                      the player, "tick:DEV:teleport/<x>/<y>", "tick:DEV:roadtest/<model>/<offset>" (see src/shim/dev_hooks.cpp).
//                      Events are applied after the frame with that number is presented, directly as game keys.
//   GTA2PORT_KEYSCRIPT test aid, "tick:key:down|up|tap|rep,..." with key = an SDL key name (up down left right return rshift
//                      escape space tab lctrl lalt ralt f1..f12, a..z, 0..9 ...). Pushes REAL SDL_KEYDOWN / SDL_KEYUP events with
//                      SDL_PushEvent at the start of the event pump, so the PADKEYS mapping, the pad layer, the quit combo and
//                      the game see them as from a keyboard (GTA2PORT_SCRIPT bypasses all of that). rep = another KEYDOWN.
//                      It does nothing unless the variable is set. GTA2PORT_LOGKEYS=1 logs every injected event and pad event.
//   GTA2PORT_SHOT      "tick,tick,..." write a BMP of the window after presenting that frame
//   GTA2PORT_OUT       directory for screenshots, default .
//   GTA2PORT_STATS     1 = print rasteriser and timing statistics every 100 frames and at exit
//   GTA2PORT_DISTRICT  wil | ste | bil: boot straight into Downtown / Residential / Industrial, no front end
//   GTA2PORT_DEBUG     "name,name=text": extra switches of the game's own debug registry key (see SeedRegistry)
//   GTA2PORT_NORAST    1 = skip the rasteriser (measurement aid)
//   GTA2PORT_CMDLINE   command line passed to the game's WinMain
//   GTA2PORT_FILELIST  1 = with GTA2PORT_STATS, list every data file opened
//   GTA2PORT_RAWOUT    file that receives every presented frame as raw RGB565 (GTA2PORT_RAWEVERY=n: every n-th frame)
//   GTA2PORT_LIVE      1 = live mode for scripts/play-live.sh: frames on stdout, pad events on stdin (see live/gta2live.c)
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <execinfo.h>
#include <ucontext.h>
#include <sys/stat.h>
#include <algorithm>
#include <string>
#include <vector>

#include <windows.h>

#include "frame.h"
#include "port_api.h"
#include "rast.h"
#include "sdl_front.h"

int __stdcall WinMain_5E53F0(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd);
extern "C" int Gta2Port_RunLoopSlice();
extern "C" void Gta2Port_StaticInit();
extern "C" void gta2_port_key(int scancode, int vk, int down, int ch);
extern "C" void gta2_port_release_all_keys();
extern "C" void gta2_port_reg_set_dword(const char* path, const char* name, DWORD value);
extern "C" void gta2_port_reg_set_string(const char* path, const char* name, const char* value);
extern "C" void gta2_port_advance_clock();
extern "C" int gta2_port_fake_clock();
extern "C" int gta2_dev_spawn_car(int model, int dx, int dy, int rot);
extern "C" int gta2_dev_teleport(int x, int y);
extern "C" void gta2_dev_print_state(unsigned frame);
extern "C" int gta2_dev_roadtest(int model, int offset);

namespace
{
SDL_Surface* gScreen = nullptr;
RastTarget gTarget = {};
std::vector<uint16_t> gInternal; // used when the internal size differs from the picture size
int gGameW = 640, gGameH = 480;  // picture size on the window (the game's reference space is 640x480)
int gIntW = 640, gIntH = 480;    // internal render size
int gOffX = 0, gOffY = 0;        // picture position inside the window
float gScaleX = 1.0f, gScaleY = 1.0f;
uint32_t gPresents = 0;
volatile sig_atomic_t gQuit = 0; // also set from the SIGHUP handler
long gMaxFrames = -1;
bool gStats = false;
bool gPadKeys = false;     // host keyboard acts as the emulated pad (GTA2PORT_PADKEYS=1)
FILE* gRaw = nullptr;      // GTA2PORT_RAWOUT: every presented frame as raw RGB565
int gRawEvery = 1;
int gLiveFd = -1;          // GTA2PORT_LIVE=1: frames to this fd (the original stdout), pad events from stdin

// ---------------------------------------------------------------- key tables
struct KeyMap
{
    int sdl;
    int dik;
    int vk;
};
const KeyMap kKeys[] = {
    {SDLK_ESCAPE, 0x01, 0x1B}, {SDLK_1, 0x02, '1'}, {SDLK_2, 0x03, '2'}, {SDLK_3, 0x04, '3'}, {SDLK_4, 0x05, '4'},
    {SDLK_5, 0x06, '5'}, {SDLK_6, 0x07, '6'}, {SDLK_7, 0x08, '7'}, {SDLK_8, 0x09, '8'}, {SDLK_9, 0x0A, '9'},
    {SDLK_0, 0x0B, '0'}, {SDLK_MINUS, 0x0C, 0xBD}, {SDLK_EQUALS, 0x0D, 0xBB}, {SDLK_BACKSPACE, 0x0E, 0x08},
    {SDLK_TAB, 0x0F, 0x09}, {SDLK_q, 0x10, 'Q'}, {SDLK_w, 0x11, 'W'}, {SDLK_e, 0x12, 'E'}, {SDLK_r, 0x13, 'R'},
    {SDLK_t, 0x14, 'T'}, {SDLK_y, 0x15, 'Y'}, {SDLK_u, 0x16, 'U'}, {SDLK_i, 0x17, 'I'}, {SDLK_o, 0x18, 'O'},
    {SDLK_p, 0x19, 'P'}, {SDLK_LEFTBRACKET, 0x1A, 0xDB}, {SDLK_RIGHTBRACKET, 0x1B, 0xDD}, {SDLK_RETURN, 0x1C, 0x0D},
    {SDLK_LCTRL, 0x1D, 0x11}, {SDLK_a, 0x1E, 'A'}, {SDLK_s, 0x1F, 'S'}, {SDLK_d, 0x20, 'D'}, {SDLK_f, 0x21, 'F'},
    {SDLK_g, 0x22, 'G'}, {SDLK_h, 0x23, 'H'}, {SDLK_j, 0x24, 'J'}, {SDLK_k, 0x25, 'K'}, {SDLK_l, 0x26, 'L'},
    {SDLK_SEMICOLON, 0x27, 0xBA}, {SDLK_QUOTE, 0x28, 0xDE}, {SDLK_BACKQUOTE, 0x29, 0xC0}, {SDLK_LSHIFT, 0x2A, 0x10},
    {SDLK_BACKSLASH, 0x2B, 0xDC}, {SDLK_z, 0x2C, 'Z'}, {SDLK_x, 0x2D, 'X'}, {SDLK_c, 0x2E, 'C'}, {SDLK_v, 0x2F, 'V'},
    {SDLK_b, 0x30, 'B'}, {SDLK_n, 0x31, 'N'}, {SDLK_m, 0x32, 'M'}, {SDLK_COMMA, 0x33, 0xBC}, {SDLK_PERIOD, 0x34, 0xBE},
    {SDLK_SLASH, 0x35, 0xBF}, {SDLK_RSHIFT, 0x36, 0x10}, {SDLK_LALT, 0x38, 0x12}, {SDLK_SPACE, 0x39, 0x20},
    {SDLK_CAPSLOCK, 0x3A, 0x14}, {SDLK_F1, 0x3B, 0x70}, {SDLK_F2, 0x3C, 0x71}, {SDLK_F3, 0x3D, 0x72}, {SDLK_F4, 0x3E, 0x73},
    {SDLK_F5, 0x3F, 0x74}, {SDLK_F6, 0x40, 0x75}, {SDLK_F7, 0x41, 0x76}, {SDLK_F8, 0x42, 0x77}, {SDLK_F9, 0x43, 0x78},
    {SDLK_F10, 0x44, 0x79}, {SDLK_F11, 0x57, 0x7A}, {SDLK_F12, 0x58, 0x7B}, {SDLK_KP_ENTER, 0x9C, 0x0D},
    {SDLK_RCTRL, 0x9D, 0x11}, {SDLK_RALT, 0xB8, 0x12}, {SDLK_HOME, 0xC7, 0x24}, {SDLK_UP, 0xC8, 0x26},
    {SDLK_PAGEUP, 0xC9, 0x21}, {SDLK_LEFT, 0xCB, 0x25}, {SDLK_RIGHT, 0xCD, 0x27}, {SDLK_END, 0xCF, 0x23},
    {SDLK_DOWN, 0xD0, 0x28}, {SDLK_PAGEDOWN, 0xD1, 0x22}, {SDLK_INSERT, 0xD2, 0x2D}, {SDLK_DELETE, 0xD3, 0x2E},
};

const KeyMap* FindKey(int sdl)
{
    for (const KeyMap& k : kKeys)
    {
        if (k.sdl == sdl)
        {
            return &k;
        }
    }
    return nullptr;
}
int VkForDik(int dik)
{
    for (const KeyMap& k : kKeys)
    {
        if (k.dik == dik)
        {
            return k.vk;
        }
    }
    return 0;
}

// The game's 12 digital actions (slot order of the registry values control\0..11) and the original's default keys.
// The defaults below are the original game's, except SPECIAL2. The pad layer below sends the key bound to the action that
// a pad button stands for (the host keys of GTA2PORT_PADKEYS are only the way a pad button reaches this layer).
const char* const kActionNames[12] = {"FORWARD", "BACKWARD", "LEFT", "RIGHT", "ATTACK", "ENTER", "JUMP", "PREV", "NEXT", "SPECIAL1", "SPECIAL2", "SPECIAL3"};
// SPECIAL2 (L2) is DIK_RMENU, not the original's DIK_LMENU: the engine's input loop swallows DIK_SPACE / DIK_TAB / DIK_RETURN
// events while it believes LAlt is down (an Alt+Tab guard), so with L2 on LAlt a held L2 ate A, X and Y presses, and ate
// their releases (stuck handbrake).
int gControl[12] = {0xC8, 0xD0, 0xCB, 0xCD, 0x1D, 0x1C, 0x39, 0x2C, 0x2D, 0x0F, 0xB8, 0x36};

// ---------------------------------------------------------------- script
struct ScriptEvent
{
    long tick;
    int dik;  // -1: a DEV command, see cmd
    int down;
    std::string cmd;
};
std::vector<ScriptEvent> gScript;
size_t gScriptPos = 0;
std::vector<long> gShots;
std::string gOutDir = ".";

// Emulated handheld pad, in the raw bit order of the handheld bitmask: UP DOWN LEFT RIGHT A B X Y L R L2 R2 SELECT START.
// Each button sends the key the game has bound to the action: D-pad = forward / backward / left / right (on foot Up and
// Down walk, Left and Right turn), A = enter/exit (and OK in menus), B = attack, X = jump/handbrake, Y = special 1,
// L = previous weapon, R = next weapon, L2 = special 2 (look), R2 = special 3, SELECT = Esc (menu back, and in the game
// the "Is that it?" prompt), START = F6 (pause).
enum { P_UP, P_DOWN, P_LEFT, P_RIGHT, P_A, P_B, P_X, P_Y, P_L, P_R, P_L2, P_R2, P_SELECT, P_START, P_COUNT };
const char* const kPadNames[P_COUNT] = {"DPAD_UP", "DPAD_DOWN", "DPAD_LEFT", "DPAD_RIGHT", "A", "B", "X", "Y", "L", "R", "L2", "R2", "SELECT", "START"};
int PadDik(int b)
{
    static const int slot[P_COUNT] = {0, 1, 2, 3, 5, 4, 6, 9, 7, 8, 10, 11, -1, -1};
    if (b == P_SELECT)
        return 0x01;
    if (b == P_START)
        return 0x40;
    return b >= 0 && b < P_COUNT ? gControl[slot[b]] : -1;
}

int ActionToDik(const std::string& name)
{
    for (int b = 0; b < P_COUNT; ++b)
    {
        if (name == kPadNames[b])
        {
            return PadDik(b);
        }
    }
    for (int i = 0; i < 12; ++i)
    {
        if (name == kActionNames[i])
        {
            return gControl[i];
        }
    }
    if (name == "UP")
        return 0xC8;
    if (name == "DOWN")
        return 0xD0;
    if (name == "LEFT_KEY")
        return 0xCB;
    if (name == "RIGHT_KEY")
        return 0xCD;
    if (name == "OK")
        return 0x1C;
    if (name == "BACK")
        return 0x01;
    if (name == "PAUSE")
        return 0x40; // F6
    if (name.compare(0, 4, "KEY_") == 0)
    {
        return static_cast<int>(strtol(name.c_str() + 4, nullptr, 16));
    }
    return -1;
}

void ParseScript(const char* text)
{
    std::string s = text;
    size_t pos = 0;
    while (pos < s.size())
    {
        size_t comma = s.find(',', pos);
        if (comma == std::string::npos)
        {
            comma = s.size();
        }
        const std::string item = s.substr(pos, comma - pos);
        pos = comma + 1;
        const size_t c1 = item.find(':');
        const size_t c2 = item.rfind(':');
        if (c1 == std::string::npos || c2 == c1)
        {
            fprintf(stderr, "GTA2PORT_SCRIPT: ignoring \"%s\"\n", item.c_str());
            continue;
        }
        const long tick = atol(item.substr(0, c1).c_str());
        const std::string name = item.substr(c1 + 1, c2 - c1 - 1);
        const std::string what = item.substr(c2 + 1);
        if (name == "DEV")
        {
            gScript.push_back({tick, -1, 0, what});
            continue;
        }
        const int dik = ActionToDik(name);
        if (dik < 0)
        {
            fprintf(stderr, "GTA2PORT_SCRIPT: unknown action \"%s\"\n", name.c_str());
            continue;
        }
        if (what == "down" || what == "tap")
        {
            gScript.push_back({tick, dik, 1, ""});
        }
        if (what == "up")
        {
            gScript.push_back({tick, dik, 0, ""});
        }
        if (what == "tap")
        {
            gScript.push_back({tick + 2, dik, 0, ""});
        }
    }
    std::stable_sort(gScript.begin(), gScript.end(), [](const ScriptEvent& a, const ScriptEvent& b) { return a.tick < b.tick; });
}

// ---------------------------------------------------------------- key script (test aid): real SDL key events
struct KeyScriptEvent
{
    long tick;
    int sym;
    int down; // 1 down, 0 up
};
std::vector<KeyScriptEvent> gKeyScript;
size_t gKeyScriptPos = 0;
bool gLogKeys = false;

int SymForName(std::string n)
{
    for (auto& c : n)
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    if (n.compare(0, 5, "sdlk_") == 0)
        n = n.substr(5);
    static const struct { const char* name; int sym; } kNames[] = {
        {"up", SDLK_UP}, {"down", SDLK_DOWN}, {"left", SDLK_LEFT}, {"right", SDLK_RIGHT}, {"return", SDLK_RETURN},
        {"rshift", SDLK_RSHIFT}, {"lshift", SDLK_LSHIFT}, {"escape", SDLK_ESCAPE}, {"space", SDLK_SPACE}, {"tab", SDLK_TAB},
        {"lctrl", SDLK_LCTRL}, {"rctrl", SDLK_RCTRL}, {"lalt", SDLK_LALT}, {"ralt", SDLK_RALT}, {"kp_enter", SDLK_KP_ENTER},
        {"delete", SDLK_DELETE}, {"backspace", SDLK_BACKSPACE}, {"f1", SDLK_F1}, {"f2", SDLK_F2}, {"f3", SDLK_F3},
        {"f4", SDLK_F4}, {"f5", SDLK_F5}, {"f6", SDLK_F6}, {"f7", SDLK_F7}, {"f8", SDLK_F8}, {"f9", SDLK_F9}, {"f10", SDLK_F10},
        {"f11", SDLK_F11}, {"f12", SDLK_F12}, {"home", SDLK_HOME}, {"end", SDLK_END}, {"pageup", SDLK_PAGEUP}, {"pagedown", SDLK_PAGEDOWN},
        {"insert", SDLK_INSERT}, {"unknown", SDLK_UNKNOWN},
    };
    for (const auto& k : kNames)
        if (n == k.name)
            return k.sym;
    if (n.size() == 1 && ((n[0] >= 'a' && n[0] <= 'z') || (n[0] >= '0' && n[0] <= '9')))
        return n[0]; // SDLK_a..z and SDLK_0..9 are their ASCII codes
    return -1;
}

// "tick:name:down|up|tap" ; tap = down at tick, up at tick+2 ; rep = another KEYDOWN (what a repeating keyboard sends)
void ParseKeyScript(const char* text)
{
    std::string s = text;
    size_t pos = 0;
    while (pos < s.size())
    {
        size_t comma = s.find(',', pos);
        if (comma == std::string::npos)
            comma = s.size();
        const std::string item = s.substr(pos, comma - pos);
        pos = comma + 1;
        const size_t c1 = item.find(':'), c2 = item.rfind(':');
        if (c1 == std::string::npos || c2 == c1)
        {
            fprintf(stderr, "GTA2PORT_KEYSCRIPT: ignoring \"%s\"\n", item.c_str());
            continue;
        }
        const long tick = atol(item.substr(0, c1).c_str());
        const int sym = SymForName(item.substr(c1 + 1, c2 - c1 - 1));
        const std::string what = item.substr(c2 + 1);
        if (sym < 0)
        {
            fprintf(stderr, "GTA2PORT_KEYSCRIPT: unknown key in \"%s\"\n", item.c_str());
            continue;
        }
        if (what == "down" || what == "tap" || what == "rep")
            gKeyScript.push_back({tick, sym, 1});
        if (what == "up")
            gKeyScript.push_back({tick, sym, 0});
        if (what == "tap")
            gKeyScript.push_back({tick + 2, sym, 0});
    }
    std::stable_sort(gKeyScript.begin(), gKeyScript.end(), [](const KeyScriptEvent& a, const KeyScriptEvent& b) { return a.tick < b.tick; });
}

void InjectKeyScript()
{
    while (gKeyScriptPos < gKeyScript.size() && gKeyScript[gKeyScriptPos].tick <= static_cast<long>(gPresents))
    {
        const KeyScriptEvent& ev = gKeyScript[gKeyScriptPos++];
        SDL_Event e;
        memset(&e, 0, sizeof(e));
        e.type = ev.down ? SDL_KEYDOWN : SDL_KEYUP;
        e.key.type = e.type;
        e.key.state = ev.down ? SDL_PRESSED : SDL_RELEASED;
        e.key.keysym.sym = static_cast<SDLKey>(ev.sym);
        e.key.keysym.unicode = ev.sym < 128 && ev.sym >= 32 ? static_cast<Uint16>(ev.sym) : 0;
        if (gLogKeys)
            fprintf(stderr, "[keyscript] frame %u: push %s sym=%d\n", gPresents, ev.down ? "KEYDOWN" : "KEYUP", ev.sym);
        if (SDL_PushEvent(&e) != 0)
            fprintf(stderr, "[keyscript] SDL_PushEvent failed\n");
    }
}

void ParseShots(const char* text)
{
    const char* p = text;
    while (*p)
    {
        char* end;
        const long v = strtol(p, &end, 10);
        if (end == p)
        {
            break;
        }
        gShots.push_back(v);
        p = *end == ',' ? end + 1 : end;
    }
}

// ---------------------------------------------------------------- screenshots (24-bit BMP, readable by sips/ffmpeg)
void SaveBmp(const char* path)
{
    FILE* f = fopen(path, "wb");
    if (!f)
    {
        fprintf(stderr, "cannot write %s\n", path);
        return;
    }
    const int W = gScreen->w, H = gScreen->h;
    const int rowBytes = (W * 3 + 3) & ~3;
    unsigned char hdr[54] = {'B', 'M'};
    const uint32_t size = 54 + rowBytes * H;
    memcpy(hdr + 2, &size, 4);
    const uint32_t off = 54, dib = 40;
    memcpy(hdr + 10, &off, 4);
    memcpy(hdr + 14, &dib, 4);
    memcpy(hdr + 18, &W, 4);
    memcpy(hdr + 22, &H, 4);
    hdr[26] = 1;
    hdr[28] = 24;
    fwrite(hdr, 1, 54, f);
    std::vector<unsigned char> row(rowBytes, 0);
    for (int y = H - 1; y >= 0; --y)
    {
        const uint16_t* src = reinterpret_cast<const uint16_t*>(static_cast<const uint8_t*>(gScreen->pixels) + y * gScreen->pitch);
        for (int x = 0; x < W; ++x)
        {
            const unsigned c = src[x];
            row[x * 3 + 0] = static_cast<unsigned char>(((c & 31) << 3) | ((c & 31) >> 2));
            row[x * 3 + 1] = static_cast<unsigned char>((((c >> 5) & 63) << 2) | (((c >> 5) & 63) >> 4));
            row[x * 3 + 2] = static_cast<unsigned char>((((c >> 11) & 31) << 3) | (((c >> 11) & 31) >> 2));
        }
        fwrite(row.data(), 1, rowBytes, f);
    }
    fclose(f);
}

// ---------------------------------------------------------------- input
void Key(int dik, int down, int ch = 0)
{
    gta2_port_key(dik, VkForDik(dik), down, ch);
}

bool gPadDown[P_COUNT];
int gComboFrames = 0;
// a pad button event from the keyboard layer, the joystick or the live viewer
void PadEvent(int b, int down)
{
    if (b >= 0 && b < P_COUNT)
    {
        if (gLogKeys)
            fprintf(stderr, "[pad] frame %u: %s %s -> dik 0x%02X\n", gPresents, kPadNames[b], down ? "down" : "up", PadDik(b));
        gPadDown[b] = down != 0;
        Key(PadDik(b), down);
    }
}
// SELECT + START held together for half a second (15 presented frames) quits, as in the other TreeFrogUI ports
void CheckQuitCombo()
{
    gComboFrames = gPadDown[P_SELECT] && gPadDown[P_START] ? gComboFrames + 1 : 0;
    if (gComboFrames >= 15)
    {
        gQuit = true;
    }
}

void PumpEvents()
{
    InjectKeyScript();
    SDL_Event e;
    while (SDL_PollEvent(&e))
    {
        switch (e.type)
        {
            case SDL_QUIT:
                gQuit = true;
                gta2_port_post_message(WM_QUIT, 0, 0);
                break;
            case SDL_ACTIVEEVENT:
                // input focus lost (an overlay, a different VT): no key-up will arrive for what is held, so let go of it all
                if ((e.active.state & SDL_APPINPUTFOCUS) && !e.active.gain)
                {
                    memset(gPadDown, 0, sizeof(gPadDown));
                    gta2_port_release_all_keys();
                }
                break;
            case SDL_KEYDOWN:
            case SDL_KEYUP:
            {
                const int down = e.type == SDL_KEYDOWN;
                if (gPadKeys)
                {
                    // host keyboard as the emulated pad (keys as in build/PLAY.md)
                    int b = -1;
                    switch (e.key.keysym.sym)
                    {
                        case SDLK_UP: b = P_UP; break;
                        case SDLK_DOWN: b = P_DOWN; break;
                        case SDLK_LEFT: b = P_LEFT; break;
                        case SDLK_RIGHT: b = P_RIGHT; break;
                        case SDLK_x: b = P_A; break;
                        case SDLK_z: b = P_B; break;
                        case SDLK_s: b = P_X; break;
                        case SDLK_a: b = P_Y; break;
                        case SDLK_q: b = P_L; break;
                        case SDLK_w: b = P_R; break;
                        case SDLK_e: b = P_L2; break;
                        case SDLK_r: b = P_R2; break;
                        case SDLK_RSHIFT: b = P_SELECT; break;
                        case SDLK_RETURN: b = P_START; break;
                        // a real Esc key is ignored here: the pad's Select is Right Shift, and Select + Start is the quit path
                        default: break;
                    }
                    if (b >= 0)
                    {
                        PadEvent(b, down);
                    }
                    break;
                }
                const KeyMap* k = FindKey(e.key.keysym.sym);
                if (k)
                {
                    const int ch = down && e.key.keysym.unicode >= 32 && e.key.keysym.unicode < 127 ? e.key.keysym.unicode : 0;
                    gta2_port_key(k->dik, k->vk, down, ch);
                }
                break;
            }
            case SDL_JOYHATMOTION:
                Key(PadDik(P_UP), (e.jhat.value & SDL_HAT_UP) != 0);
                Key(PadDik(P_DOWN), (e.jhat.value & SDL_HAT_DOWN) != 0);
                Key(PadDik(P_LEFT), (e.jhat.value & SDL_HAT_LEFT) != 0);
                Key(PadDik(P_RIGHT), (e.jhat.value & SDL_HAT_RIGHT) != 0);
                break;
            case SDL_JOYBUTTONDOWN:
            case SDL_JOYBUTTONUP:
            {
                // GUESSED button numbering (untested on a handheld): SDL joystick button n = pad bit 4 + n (A, B, X, Y, L, R, L2, R2, SELECT, START)
                const int b = e.jbutton.button + P_A;
                if (b >= P_A && b < P_COUNT)
                {
                    PadEvent(b, e.type == SDL_JOYBUTTONDOWN);
                }
                break;
            }
            default:
                break;
        }
    }
}

void RunScript()
{
    while (gScriptPos < gScript.size() && gScript[gScriptPos].tick <= static_cast<long>(gPresents))
    {
        const ScriptEvent& ev = gScript[gScriptPos++];
        if (ev.dik >= 0)
        {
            Key(ev.dik, ev.down);
            continue;
        }
        // DEV commands (test aids, not game features): spawncar/<model>/<dx>/<dy>/<rot>, teleport/<x>/<y>, state
        int a = 0, b = 0, c = 0, d = 0;
        if (sscanf(ev.cmd.c_str(), "spawncar/%d/%d/%d/%d", &a, &b, &c, &d) == 4)
        {
            fprintf(stderr, "[dev] spawncar model %d at +(%d,%d) -> %d\n", a, b, c, gta2_dev_spawn_car(a, b, c, d));
        }
        else if (sscanf(ev.cmd.c_str(), "teleport/%d/%d", &a, &b) == 2)
        {
            fprintf(stderr, "[dev] teleport to block (%d,%d) -> %d\n", a, b, gta2_dev_teleport(a, b));
        }
        else if (sscanf(ev.cmd.c_str(), "roadtest/%d/%d", &a, &b) == 2)
        {
            fprintf(stderr, "[dev] roadtest -> %d\n", gta2_dev_roadtest(a, b));
        }
        else if (ev.cmd == "state")
        {
            gta2_dev_print_state(gPresents);
        }
        else
        {
            fprintf(stderr, "[dev] unknown command \"%s\"\n", ev.cmd.c_str());
        }
    }
}


// write the window surface as raw RGB565 rows (what a recording or the live viewer reads)
bool WriteAll(int fd, const void* data, size_t n)
{
    const uint8_t* p = static_cast<const uint8_t*>(data);
    while (n)
    {
        const ssize_t w = write(fd, p, n);
        if (w < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            return false;
        }
        p += w;
        n -= static_cast<size_t>(w);
    }
    return true;
}

void WriteFrames()
{
    if (!gRaw && gLiveFd < 0)
    {
        return;
    }
    if (gRaw && (gPresents - 1) % static_cast<uint32_t>(gRawEvery) == 0)
    {
        for (int y = 0; y < gScreen->h; ++y)
        {
            fwrite(static_cast<const uint8_t*>(gScreen->pixels) + y * gScreen->pitch, 1, static_cast<size_t>(gScreen->w) * 2, gRaw);
        }
    }
    if (gLiveFd >= 0)
    {
        for (int y = 0; y < gScreen->h; ++y)
        {
            if (!WriteAll(gLiveFd, static_cast<const uint8_t*>(gScreen->pixels) + y * gScreen->pitch, static_cast<size_t>(gScreen->w) * 2))
            {
                gLiveFd = -1; // the viewer went away
                gQuit = true;
                return;
            }
        }
    }
}

// live mode: 2-byte events on stdin, [1 = down / 0 = up, pad button 0..13]; [x, 255] = quit
void ReadLiveInput()
{
    if (gLiveFd < 0)
    {
        return;
    }
    uint8_t buf[128];
    const ssize_t n = read(0, buf, sizeof(buf));
    if (n == 0)
    {
        gQuit = true; // stdin closed: the viewer is gone
        return;
    }
    static uint8_t carry;
    static bool haveCarry = false;
    for (ssize_t i = 0; i < n; ++i)
    {
        if (!haveCarry)
        {
            carry = buf[i];
            haveCarry = true;
            continue;
        }
        haveCarry = false;
        if (buf[i] == 255)
        {
            gQuit = true;
        }
        else if (buf[i] < P_COUNT)
        {
            if (getenv("GTA2PORT_LOGKEYS"))
            {
                fprintf(stderr, "[pad] frame %u: %s %s\n", gPresents, kPadNames[buf[i]], carry ? "down" : "up");
            }
            PadEvent(buf[i], carry != 0);
        }
    }
}

void PrintStats(const char* tag)
{
    const RastStats& s = gRastStats;
    fprintf(stderr, "[stats %s] frames=%u tris=%llu drawn=%llu rejected=%llu spans=%llu pixels=%llu gouraud=%llu persp=%llu lutBuilds=%llu lutHits=%llu\n",
            tag, gPresents, (unsigned long long)s.tris, (unsigned long long)s.trisDrawn, (unsigned long long)s.trisRejected,
            (unsigned long long)s.spans, (unsigned long long)s.pixels, (unsigned long long)s.gouraudTris, (unsigned long long)s.persTris,
            (unsigned long long)s.lutBuilds, (unsigned long long)s.lutHits);
}

void SetupVideo(int winW, int winH)
{
    gScreen = SDL_SetVideoMode(winW, winH, 16, SDL_SWSURFACE);
    if (!gScreen)
    {
        fprintf(stderr, "SDL_SetVideoMode(%d,%d,16) failed: %s\n", winW, winH, SDL_GetError());
        exit(1);
    }
    if (gScreen->format->BitsPerPixel != 16 || gScreen->format->Rmask != 0xF800 || gScreen->format->Gmask != 0x07E0)
    {
        fprintf(stderr, "warning: video surface is not RGB565 (bpp=%d R=%08x G=%08x)\n", gScreen->format->BitsPerPixel, gScreen->format->Rmask, gScreen->format->Gmask);
    }
    // SDL may hand back a surface that differs from the request (a framebuffer driver adjusts the mode): use the real size
    if (gScreen->w != winW || gScreen->h != winH)
    {
        fprintf(stderr, "video mode %dx%d requested, SDL gave %dx%d: using what SDL gave\n", winW, winH, gScreen->w, gScreen->h);
        winW = gScreen->w;
        winH = gScreen->h;
    }
    gGameW = 640;
    gGameH = 480;
    if (winW < gGameW || winH < gGameH)
    {
        fprintf(stderr, "the %dx%d screen is smaller than the 640x480 picture: the picture is cropped\n", winW, winH);
    }
    gOffX = winW > gGameW ? (winW - gGameW) / 2 : 0;
    gOffY = winH > gGameH ? (winH - gGameH) / 2 : 0;
    if (gIntW == gGameW && gIntH == gGameH)
    {
        // draw straight into the window surface
        gTarget.px = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(gScreen->pixels) + gOffY * gScreen->pitch + gOffX * 2);
        gTarget.pitch = gScreen->pitch / 2;
        gTarget.w = gIntW < winW ? gIntW : winW;
        gTarget.h = gIntH < winH ? gIntH : winH;
    }
    else
    {
        gInternal.assign(static_cast<size_t>(gIntW) * gIntH, 0);
        gTarget.px = gInternal.data();
        gTarget.pitch = gIntW;
        gTarget.w = gIntW;
        gTarget.h = gIntH;
    }
    gScaleX = static_cast<float>(gIntW) / 640.0f;
    gScaleY = static_cast<float>(gIntH) / 480.0f;
}

void UpscaleToWindow()
{
    // nearest-neighbour from the internal buffer to the 640x480 picture area
    for (int y = 0; y < gGameH && y + gOffY < gScreen->h; ++y)
    {
        const int sy = y * gIntH / gGameH;
        const uint16_t* src = gInternal.data() + sy * gIntW;
        uint16_t* dst = reinterpret_cast<uint16_t*>(static_cast<uint8_t*>(gScreen->pixels) + (y + gOffY) * gScreen->pitch) + gOffX;
        for (int x = 0; x < gGameW && x + gOffX < gScreen->w; ++x)
        {
            dst[x] = src[x * gIntW / gGameW];
        }
    }
}
} // namespace

const RastTarget* Port_Target()
{
    return &gTarget;
}
float Port_ScaleX()
{
    return gScaleX;
}
float Port_ScaleY()
{
    return gScaleY;
}

extern "C" {
uint32_t gta2_port_present_count()
{
    return gPresents;
}

void gta2_frame_clear(uint8_t r, uint8_t g, uint8_t b, int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    // the game asks for rectangles in its 640x480 space
    rast_fill_rect(gTarget, rast_rgb(r, g, b), static_cast<int>(left * gScaleX), static_cast<int>(top * gScaleY),
                   static_cast<int>(right * gScaleX + 0.999f), static_cast<int>(bottom * gScaleY + 0.999f));
}

void gta2_frame_present()
{
    if (!gInternal.empty())
    {
        UpscaleToWindow();
    }
    SDL_Flip(gScreen);
    ++gPresents;
    WriteFrames();
    gta2_port_advance_clock();
    if (std::find(gShots.begin(), gShots.end(), static_cast<long>(gPresents)) != gShots.end())
    {
        char path[512];
        snprintf(path, sizeof(path), "%s/frame_%05u.bmp", gOutDir.c_str(), gPresents);
        SaveBmp(path);
        fprintf(stderr, "[shot] %s\n", path);
    }
    PumpEvents();
    ReadLiveInput();
    CheckQuitCombo();
    RunScript();
    if (gMaxFrames >= 0 && static_cast<long>(gPresents) >= gMaxFrames)
    {
        gQuit = true;
    }
    if (gStats && gPresents % 100 == 0)
    {
        PrintStats("run");
    }
}
} // extern "C"

static void SeedRegistry()
{
    const char* root = "hklm\\software\\dma design ltd\\gta2";
    char path[128];
    snprintf(path, sizeof(path), "%s\\screen", root);
    gta2_port_reg_set_dword(path, "start_mode", 0);
    gta2_port_reg_set_dword(path, "do_play_movie", 0); // Bink movies are not played
    snprintf(path, sizeof(path), "%s\\control", root);
    for (int i = 0; i < 12; ++i)
    {
        char slot[8];
        snprintf(slot, sizeof(slot), "%d", i);
        gta2_port_reg_set_dword(path, slot, static_cast<DWORD>(gControl[i]));
    }
    // the 10.5 executable is the "freeloader" edition that unlocked districts through this value (2 = all three)
    gta2_port_reg_set_dword("hklm\\software\\freeloader.com\\gta2", "cityinstalled", 2);
    snprintf(path, sizeof(path), "%s\\debug", root);
    // The game's own debug switches live here. A DWORD value counts as "on" by merely existing, so only set the ones asked for.
    //   GTA2PORT_DISTRICT=bil|ste|wil   boot straight into that district: wil = Downtown, ste = Residential, bil = Industrial; no front end
    //   GTA2PORT_DEBUG=a,b=c            extra switches: "name" = on, "name=text" = string value (mapname, stylename, scriptname ...)
    const char* district = getenv("GTA2PORT_DISTRICT");
    if (district && *district)
    {
        gta2_port_reg_set_dword(path, "skip_frontend", 1);
        gta2_port_reg_set_string(path, "mapname", (std::string(district) + ".gmp").c_str());
        gta2_port_reg_set_string(path, "stylename", (std::string(district) + ".sty").c_str());
        gta2_port_reg_set_string(path, "scriptname", (std::string(district) + ".scr").c_str());
    }
    if (const char* extra = getenv("GTA2PORT_DEBUG"))
    {
        std::string all = extra;
        size_t pos = 0;
        while (pos < all.size())
        {
            size_t comma = all.find(',', pos);
            if (comma == std::string::npos)
            {
                comma = all.size();
            }
            const std::string item = all.substr(pos, comma - pos);
            pos = comma + 1;
            const size_t eq = item.find('=');
            if (eq == std::string::npos)
            {
                gta2_port_reg_set_dword(path, item.c_str(), 1);
            }
            else
            {
                gta2_port_reg_set_string(path, item.substr(0, eq).c_str(), item.substr(eq + 1).c_str());
            }
        }
    }
    snprintf(path, sizeof(path), "%s\\option", root);
    gta2_port_reg_set_string(path, "language", "e");
}

static bool ParseSize(const char* text, int* w, int* h)
{
    int a, b;
    if (text && sscanf(text, "%dx%d", &a, &b) == 2 && a >= 160 && b >= 120 && a <= 2048 && b <= 1536)
    {
        *w = a;
        *h = b;
        return true;
    }
    return false;
}

// Crash report: fault address, pc, ra and a raw backtrace (resolve with mipsel-linux-gnu-addr2line -f -C -e out/gta2).
bool Port_FixupUnaligned(const siginfo_t* info, ucontext_t* uc);
void Port_UnalignedReport(FILE* f);
extern "C" void Port_HeapReport(FILE* f);
extern "C" void gta2_port_file_report(FILE* out);
extern "C" void gta2_port_check_saves();

static void AlarmExit(int)
{
    _exit(139); // SDL_Quit in the crash handler did not return
}

static void HangupQuit(int)
{
    gQuit = 1; // SIGHUP (the terminal or the launcher went away): leave like on SIGTERM, through the normal exit path
}

static void CrashHandler(int sig, siginfo_t* info, void* ctx)
{
    ucontext_t* uc = static_cast<ucontext_t*>(ctx);
    if (sig == SIGBUS && Port_FixupUnaligned(info, uc))
    {
        return; // an unaligned integer load/store was emulated; carry on
    }
    static volatile sig_atomic_t inCrash = 0;
    if (inCrash)
    {
        _exit(139); // a crash (or abort() in a corrupt heap) while reporting a crash: stop, do not recurse
    }
    inCrash = 1;
    fprintf(stderr, "\n[crash] signal %d at address %p, pc=%08lx ra=%08lx sp=%08lx, frame %u\n", sig, info->si_addr,
            static_cast<unsigned long>(uc->uc_mcontext.pc), static_cast<unsigned long>(uc->uc_mcontext.gregs[31]),
            static_cast<unsigned long>(uc->uc_mcontext.gregs[29]), gPresents);
    void* frames[40];
    const int n = backtrace(frames, 40);
    Port_UnalignedReport(stderr);
    fprintf(stderr, "[crash] backtrace:");
    for (int i = 0; i < n; ++i)
    {
        fprintf(stderr, " %p", frames[i]);
    }
    fprintf(stderr, "\n");
    // give the screen back (fbcon: leave graphics mode, so the console is usable again); if that hangs, the alarm ends it
    signal(SIGALRM, AlarmExit);
    alarm(2);
    SDL_Quit();
    _exit(139);
}

int main(int argc, char** argv)
{
    {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_sigaction = CrashHandler;
        sa.sa_flags = SA_SIGINFO;
        sigaction(SIGSEGV, &sa, nullptr);
        sigaction(SIGBUS, &sa, nullptr);
        sigaction(SIGILL, &sa, nullptr);
        sigaction(SIGFPE, &sa, nullptr);
        sigaction(SIGABRT, &sa, nullptr);
        // the first backtrace() allocates (static link, no .eh_frame_hdr): do it now, not inside a crash handler
        void* warm[2];
        backtrace(warm, 2);
        // SIGHUP ends the run like SIGTERM (SDL turns SIGTERM and SIGINT into a quit event); a broken pipe (live mode:
        // the viewer died) is an error return from write(), not a death
        signal(SIGHUP, HangupQuit);
        signal(SIGPIPE, SIG_IGN);
    }
    const char* root = argc > 1 ? argv[1] : getenv("GTA2PORT_ROOT");
    if (!root)
    {
        root = "gameroot";
    }
    int winW = 640, winH = 480;
    if (getenv("GTA2PORT_SCREEN") && !ParseSize(getenv("GTA2PORT_SCREEN"), &winW, &winH))
    {
        fprintf(stderr, "GTA2PORT_SCREEN=\"%s\" ignored (expected WxH between 160x120 and 2048x1536): using 640x480\n", getenv("GTA2PORT_SCREEN"));
    }
    if (getenv("GTA2PORT_INTERNAL") && !ParseSize(getenv("GTA2PORT_INTERNAL"), &gIntW, &gIntH))
    {
        fprintf(stderr, "GTA2PORT_INTERNAL=\"%s\" ignored (expected WxH between 160x120 and 2048x1536): using 640x480\n", getenv("GTA2PORT_INTERNAL"));
    }
    rast_set_perspective(getenv("GTA2PORT_PERSP") && atoi(getenv("GTA2PORT_PERSP")) != 0);
    rast_set_disabled(getenv("GTA2PORT_NORAST") && atoi(getenv("GTA2PORT_NORAST")) != 0);
    if (getenv("GTA2PORT_FRAMES"))
    {
        gMaxFrames = atol(getenv("GTA2PORT_FRAMES"));
    }
    gStats = getenv("GTA2PORT_STATS") && atoi(getenv("GTA2PORT_STATS")) != 0;
    gPadKeys = getenv("GTA2PORT_PADKEYS") && atoi(getenv("GTA2PORT_PADKEYS")) != 0;
    if (getenv("GTA2PORT_RAWEVERY"))
    {
        gRawEvery = atoi(getenv("GTA2PORT_RAWEVERY")) > 0 ? atoi(getenv("GTA2PORT_RAWEVERY")) : 1;
    }
    if (getenv("GTA2PORT_RAWOUT"))
    {
        gRaw = fopen(getenv("GTA2PORT_RAWOUT"), "wb");
        if (!gRaw)
        {
            fprintf(stderr, "cannot write %s\n", getenv("GTA2PORT_RAWOUT"));
            return 2;
        }
    }
    if (getenv("GTA2PORT_LIVE") && atoi(getenv("GTA2PORT_LIVE")) != 0)
    {
        gLiveFd = dup(1);
        dup2(2, 1); // the game's own printf noise goes to stderr; stdout carries frames only
        fcntl(0, F_SETFL, fcntl(0, F_GETFL) | O_NONBLOCK);
        gPadKeys = true;
    }
    if (getenv("GTA2PORT_SCRIPT"))
    {
        ParseScript(getenv("GTA2PORT_SCRIPT"));
    }
    gLogKeys = getenv("GTA2PORT_LOGKEYS") && atoi(getenv("GTA2PORT_LOGKEYS")) != 0;
    if (getenv("GTA2PORT_KEYSCRIPT"))
    {
        ParseKeyScript(getenv("GTA2PORT_KEYSCRIPT"));
    }
    if (getenv("GTA2PORT_SHOT"))
    {
        ParseShots(getenv("GTA2PORT_SHOT"));
    }
    if (getenv("GTA2PORT_OUT"))
    {
        gOutDir = getenv("GTA2PORT_OUT");
        mkdir(gOutDir.c_str(), 0755);
    }
    if (chdir(root) != 0)
    {
        fprintf(stderr, "cannot enter game root \"%s\" (it must contain data/)\n", root);
        return 2;
    }
    gta2_port_check_saves();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) < 0)
    {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    atexit(SDL_Quit);
    SDL_EnableUNICODE(1);
    SDL_ShowCursor(SDL_DISABLE);
    if (SDL_NumJoysticks() > 0)
    {
        SDL_JoystickOpen(0);
    }
    SetupVideo(winW, winH);
    SeedRegistry();

    Gta2Port_StaticInit(); // what the original's C runtime start-up did
    static char cmd[256] = "";
    if (getenv("GTA2PORT_CMDLINE"))
    {
        strncpy(cmd, getenv("GTA2PORT_CMDLINE"), sizeof(cmd) - 1);
    }
    const int r = WinMain_5E53F0(reinterpret_cast<HINSTANCE>(0x400000), nullptr, cmd, SW_SHOWNORMAL);
    if (r != 0x7FFFFFFF)
    {
        fprintf(stderr, "WinMain returned %d during start-up\n", r);
        return r ? r : 3;
    }
    int code = 0;
    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    while (!gQuit)
    {
        const uint32_t before = gPresents;
        const int s = Gta2Port_RunLoopSlice();
        if (s != -1)
        {
            code = s;
            break;
        }
        if (gPresents == before && !gta2_port_fake_clock())
        {
            SDL_Delay(1); // the game is waiting for its next 30 Hz tick: do not spin
        }
    }
    struct timespec t1;
    clock_gettime(CLOCK_MONOTONIC, &t1);
    const double sec = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
    fprintf(stderr, "[done] %u frames presented in %.2f s wall time (%.2f frames/s), exit code %d\n", gPresents, sec, gPresents / (sec > 0 ? sec : 1), code);
    if (gStats)
    {
        PrintStats("final");
        Port_HeapReport(stderr);
        gta2_port_file_report(stderr);
    }
    Port_UnalignedReport(stderr);
    if (gRaw)
    {
        fclose(gRaw);
    }
    return code;
}

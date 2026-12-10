// MSVC C-runtime behaviour the game relies on, for the mipsel/SDL build.
// Adapted from gta2-browser (MIT, (c) 2026 M1sterMo), crt_compat.cpp; the file layer is rewritten.
//
// wchar_t is 2 bytes here (-fshort-wchar) while the C library assumes 4, so
// the wide-string functions the game uses are reimplemented over UTF-16.
// File paths arrive Windows-style ("data\\Bil.sty") with the original's mixed case, while the SD card
// (FAT/exFAT under Linux) and the host test mounts differ in case rules. Every path is therefore resolved
// component by component, case-insensitively, against the real directory contents (cached).
#include <ctype.h>
#include <errno.h>
#include <dirent.h>
#include <io.h>
#include <map>
#include <string>
#include <vector>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#undef fopen
#undef fclose
#undef remove
#undef wcslen
#undef wcscpy
#undef wcsncpy
#undef wcscmp
#undef wcstombs
#undef mbstowcs
#undef swprintf
#undef vswprintf

namespace
{
std::string Lowered(const std::string& s)
{
    std::string out = s;
    for (char& c : out)
    {
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

// Resolves one directory level: the real name of `comp` inside `dir` ("" = current directory).
bool FindEntryCI(const std::string& dir, const std::string& comp, std::string* real)
{
    const std::string exact = dir.empty() ? comp : dir + "/" + comp;
    struct stat st;
    if (stat(exact.c_str(), &st) == 0)
    {
        *real = comp; // exact spelling exists (fast path, no directory scan)
        return true;
    }
    DIR* d = opendir(dir.empty() ? "." : dir.c_str());
    if (!d)
    {
        return false;
    }
    bool found = false;
    while (dirent* e = readdir(d))
    {
        if (strcasecmp(e->d_name, comp.c_str()) == 0)
        {
            *real = e->d_name;
            found = true;
            break;
        }
    }
    closedir(d);
    return found;
}

std::string NormalisePath(const char* path)
{
    std::string in;
    for (const char* p = path; *p; ++p)
    {
        in.push_back(*p == '\\' ? '/' : *p);
    }
    while (in.size() > 2 && in[0] == '.' && in[1] == '/')
    {
        in.erase(0, 2);
    }
    // The game looks for its music CD as "<drive>:\GTAUDIO\". The music files are
    // installed in data/GTAudio, so drive C stands in for the CD.
    if (in.size() >= 10 && strncasecmp(in.c_str(), "c:/gtaudio", 10) == 0)
    {
        in = "data/GTAudio" + in.substr(10);
    }
    static std::map<std::string, std::string> cache; // lowercased request -> real path
    const std::string key = Lowered(in);
    auto hit = cache.find(key);
    if (hit != cache.end())
    {
        return hit->second;
    }
    std::string out; // path resolved so far ("" = current directory)
    bool complete = true;
    size_t pos = 0;
    if (!in.empty() && in[0] == '/')
    {
        out = "/";
        pos = 1;
    }
    while (pos <= in.size())
    {
        size_t slash = in.find('/', pos);
        if (slash == std::string::npos)
        {
            slash = in.size();
        }
        const std::string comp = in.substr(pos, slash - pos);
        pos = slash + 1;
        if (comp.empty() || comp == ".")
        {
            continue;
        }
        std::string real;
        if (comp == "..")
        {
            real = comp;
        }
        else if (complete && FindEntryCI(out, comp, &real))
        {
            // existing entry, real spelling found
        }
        else
        {
            real = Lowered(comp); // new or missing name (a file about to be created): lowercase, as the port always did
            complete = false;
        }
        if (!out.empty() && out != "/")
        {
            out += "/";
        }
        out += real;
    }
    if (out.empty())
    {
        out = ".";
    }
    if (complete)
    {
        cache[key] = out;
    }
    return out;
}

void AppendWide(std::vector<wchar_t>& out, const char* s)
{
    while (*s)
    {
        out.push_back(static_cast<unsigned char>(*s++));
    }
}

void AppendWide(std::vector<wchar_t>& out, const wchar_t* s)
{
    while (*s)
    {
        out.push_back(*s++);
    }
}
} // namespace

extern "C" {

size_t gta2_wcslen(const wchar_t* s)
{
    size_t n = 0;
    while (s[n])
    {
        ++n;
    }
    return n;
}

wchar_t* gta2_wcscpy(wchar_t* d, const wchar_t* s)
{
    wchar_t* r = d;
    while ((*d++ = *s++))
    {
    }
    return r;
}

wchar_t* gta2_wcsncpy(wchar_t* d, const wchar_t* s, size_t n)
{
    size_t i = 0;
    for (; i < n && s[i]; ++i)
    {
        d[i] = s[i];
    }
    for (; i < n; ++i)
    {
        d[i] = 0;
    }
    return d;
}

int gta2_wcscmp(const wchar_t* a, const wchar_t* b)
{
    while (*a && *a == *b)
    {
        ++a;
        ++b;
    }
    return static_cast<int>(static_cast<unsigned short>(*a)) - static_cast<int>(static_cast<unsigned short>(*b));
}

size_t gta2_wcstombs(char* d, const wchar_t* s, size_t n)
{
    size_t i = 0;
    for (; s[i]; ++i)
    {
        if (d)
        {
            if (i >= n)
            {
                return n;
            }
            d[i] = s[i] < 0x100 ? static_cast<char>(s[i]) : '?';
        }
    }
    if (d && i < n)
    {
        d[i] = 0;
    }
    return i;
}

size_t gta2_mbstowcs(wchar_t* d, const char* s, size_t n)
{
    size_t i = 0;
    for (; s[i]; ++i)
    {
        if (d)
        {
            if (i >= n)
            {
                return n;
            }
            d[i] = static_cast<unsigned char>(s[i]);
        }
    }
    if (d && i < n)
    {
        d[i] = 0;
    }
    return i;
}

// MSVC wide printf: %s is a wide string and %S a narrow one, the reverse of C99.
int gta2_vswprintf(wchar_t* buf, const wchar_t* fmt, va_list ap)
{
    std::vector<wchar_t> out;
    for (const wchar_t* f = fmt; *f;)
    {
        if (*f != L'%')
        {
            out.push_back(*f++);
            continue;
        }
        std::string spec = "%";
        ++f;
        while (*f == L'-' || *f == L'+' || *f == L' ' || *f == L'#' || *f == L'0')
        {
            spec.push_back(static_cast<char>(*f++));
        }
        while (*f && (*f == L'*' || (*f >= L'0' && *f <= L'9') || *f == L'.'))
        {
            if (*f == L'*')
            {
                spec += std::to_string(va_arg(ap, int));
                ++f;
            }
            else
            {
                spec.push_back(static_cast<char>(*f++));
            }
        }
        bool isLong = false;
        bool isShort = false;
        while (*f == L'l' || *f == L'h' || *f == L'I' || *f == L'w')
        {
            isLong |= *f == L'l' || *f == L'w';
            isShort |= *f == L'h';
            ++f;
        }
        const wchar_t conv = *f ? *f++ : 0;
        char tmp[512];
        switch (conv)
        {
            case L'%':
                out.push_back(L'%');
                break;
            case L'c':
                out.push_back(static_cast<wchar_t>(va_arg(ap, int)));
                break;
            case L's':
            {
                if (isShort)
                {
                    AppendWide(out, va_arg(ap, const char*));
                    break;
                }
                const wchar_t* s = va_arg(ap, const wchar_t*);
                // Width/precision for wide strings: format a padded narrow placeholder
                // of the right length, then substitute the characters.
                std::vector<wchar_t> w;
                AppendWide(w, s ? s : L"(null)");
                std::string narrow(w.size(), 'x');
                spec += "s";
                snprintf(tmp, sizeof(tmp), spec.c_str(), narrow.c_str());
                size_t wi = 0;
                for (const char* t = tmp; *t; ++t)
                {
                    out.push_back(*t == 'x' && wi < w.size() ? w[wi++] : static_cast<wchar_t>(*t));
                }
                break;
            }
            case L'S':
            {
                const char* s = va_arg(ap, const char*);
                spec += "s";
                snprintf(tmp, sizeof(tmp), spec.c_str(), s ? s : "(null)");
                AppendWide(out, tmp);
                break;
            }
            case L'd':
            case L'i':
            case L'u':
            case L'x':
            case L'X':
            case L'o':
                spec.push_back(static_cast<char>(conv));
                snprintf(tmp, sizeof(tmp), spec.c_str(), va_arg(ap, int));
                AppendWide(out, tmp);
                break;
            case L'f':
            case L'g':
            case L'e':
                spec.push_back(static_cast<char>(conv));
                snprintf(tmp, sizeof(tmp), spec.c_str(), va_arg(ap, double));
                AppendWide(out, tmp);
                break;
            case L'p':
                snprintf(tmp, sizeof(tmp), "%p", va_arg(ap, void*));
                AppendWide(out, tmp);
                break;
            default:
                break;
        }
        (void)isLong;
    }
    for (size_t i = 0; i < out.size(); ++i)
    {
        buf[i] = out[i];
    }
    buf[out.size()] = 0;
    return static_cast<int>(out.size());
}

int gta2_swprintf(wchar_t* buf, const wchar_t* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const int n = gta2_vswprintf(buf, fmt, ap);
    va_end(ap);
    return n;
}

char* gta2_itoa(int value, char* buf, int radix)
{
    if (radix == 10)
    {
        sprintf(buf, "%d", value);
        return buf;
    }
    unsigned v = static_cast<unsigned>(value);
    char tmp[40];
    int n = 0;
    do
    {
        const unsigned d = v % radix;
        tmp[n++] = static_cast<char>(d < 10 ? '0' + d : 'a' + d - 10);
        v /= radix;
    } while (v);
    for (int i = 0; i < n; ++i)
    {
        buf[i] = tmp[n - 1 - i];
    }
    buf[n] = 0;
    return buf;
}

wchar_t* gta2_itow(int value, wchar_t* buf, int radix)
{
    char tmp[40];
    gta2_itoa(value, tmp, radix);
    int i = 0;
    for (; tmp[i]; ++i)
    {
        buf[i] = static_cast<unsigned char>(tmp[i]);
    }
    buf[i] = 0;
    return buf;
}

char* gta2_strupr(char* s)
{
    for (char* p = s; *p; ++p)
    {
        *p = static_cast<char>(toupper(static_cast<unsigned char>(*p)));
    }
    return s;
}

// every file opened for reading, with its size (data loaded per district, M5)
struct FileRec
{
    std::string path;
    long size;
};
static std::vector<FileRec>& FileLog()
{
    static std::vector<FileRec> log;
    return log;
}

void gta2_port_file_report(FILE* out)
{
    long total = 0;
    std::vector<FileRec> uniq;
    for (const FileRec& r : FileLog())
    {
        bool seen = false;
        for (const FileRec& u : uniq)
        {
            seen = seen || u.path == r.path;
        }
        if (!seen)
        {
            uniq.push_back(r);
            total += r.size;
        }
    }
    if (getenv("GTA2PORT_FILELIST"))
    {
        for (const FileRec& u : uniq)
        {
            fprintf(out, "[file] %ld %s\n", u.size, u.path.c_str());
        }
    }
    fprintf(out, "[files] %zu distinct files opened for reading, %.2f MiB in total; largest:", uniq.size(), total / 1048576.0);
    for (int pass = 0; pass < 10; ++pass)
    {
        int best = -1;
        for (size_t i = 0; i < uniq.size(); ++i)
        {
            if (uniq[i].size >= 0 && (best < 0 || uniq[i].size > uniq[best].size))
            {
                best = static_cast<int>(i);
            }
        }
        if (best < 0)
        {
            break;
        }
        fprintf(out, " %s=%.2fMiB", uniq[best].path.c_str(), uniq[best].size / 1048576.0);
        uniq[best].size = -1;
    }
    fprintf(out, "\n");
}

// Saves (everything the game writes below player/) are written to "<name>.tmp" and renamed over the real name when the
// file was closed without an error. The engine opens the final name with "wb" and writes it in place, so a power loss or a
// full card in the middle left a zero-length or half-length save, and the next start ended with "Fatal Error 15/17".
namespace
{
struct PendingWrite
{
    std::string tmp, final;
};
std::map<FILE*, PendingWrite>& Pending()
{
    static std::map<FILE*, PendingWrite> m;
    return m;
}
// the path of every stream open for reading (for the message when a data file ends too early)
std::map<FILE*, std::string>& ReadNames()
{
    static std::map<FILE*, std::string> m;
    return m;
}
} // namespace

FILE* gta2_fopen(const char* path, const char* mode)
{
    const std::string norm = NormalisePath(path);
    const bool writing = strchr(mode, 'w') != nullptr;
    // (NormalisePath returns the spelling that is on the card, so a folder called "Player" is matched as well)
    const bool atomic = writing && !strchr(mode, '+') && strncasecmp(norm.c_str(), "player/", 7) == 0;
    const std::string target = atomic ? norm + ".tmp" : norm;
    FILE* f = fopen(target.c_str(), mode);
    if (f && atomic)
    {
        Pending()[f] = {target, norm};
    }
    if (f && strchr(mode, 'r'))
    {
        ReadNames()[f] = norm;
    }
    if (f && strchr(mode, 'r') && !strchr(mode, '+'))
    {
        struct stat st;
        if (fstat(fileno(f), &st) == 0)
        {
            // A data file of length 0 is a copy to the card that was cut off (no file of the game is empty). The engine does
            // not look: an empty keyboard file looped for ever, an empty test1.seq sent the front end into an endless loop.
            // Stop with a message that names the file. Exit code 26, as for a file that ends too early (see __wrap_fgetc).
            if (st.st_size == 0 && S_ISREG(st.st_mode) && strncasecmp(norm.c_str(), "data/", 5) == 0)
            {
                fprintf(stderr, "Fatal Error 26: empty data file: %s (the copy to the card was probably interrupted): copy it again from your game\n",
                        norm.c_str());
                exit(26); // through atexit: SDL_Quit gives the screen back
            }
            // The engine takes a stage list (data/*.seq) without a "MAIN" block for a valid one and then searches for an
            // unlocked stage for ever. A file that is blank or all NUL bytes (what some file systems leave after a power loss:
            // the right size, no content) would do that, so look for "MAIN" in it.
            const size_t nl = norm.size();
            if (S_ISREG(st.st_mode) && st.st_size < 65536 && nl > 4 && strcasecmp(norm.c_str() + nl - 4, ".seq") == 0 &&
                strncasecmp(norm.c_str(), "data/", 5) == 0)
            {
                std::vector<char> text(static_cast<size_t>(st.st_size) + 1, 0);
                const ssize_t got = pread(fileno(f), text.data(), static_cast<size_t>(st.st_size), 0); // leaves the stream where it is
                bool hasMain = false;
                for (ssize_t i = 0; i + 4 <= got && !hasMain; ++i)
                {
                    hasMain = memcmp(&text[i], "MAIN", 4) == 0;
                }
                if (!hasMain)
                {
                    fprintf(stderr, "Fatal Error 26: damaged data file: %s has no stage list (no MAIN block): copy it again from your game\n",
                            norm.c_str());
                    exit(26);
                }
            }
            FileLog().push_back({norm, static_cast<long>(st.st_size)});
        }
    }
    if (!f && (writing || strchr(mode, 'a')))
    {
        fprintf(stderr, "cannot write %s: %s\n", norm.c_str(), strerror(errno)); // the engine only says "Install ... episode"
    }
    if (!f && !writing && !strchr(mode, 'a'))
    {
        // reading a file that is not there is normal for the game (optional files); log it once per path
        static std::map<std::string, int> seen;
        if (seen[norm]++ == 0)
        {
            fprintf(stderr, "fopen(\"%s\" -> \"%s\", \"%s\"): %s\n", path, norm.c_str(), mode, strerror(errno));
        }
    }
    return f;
}

int gta2_fclose(FILE* f)
{
    ReadNames().erase(f);
    auto it = Pending().find(f);
    if (it == Pending().end())
    {
        return fclose(f);
    }
    const PendingWrite w = it->second;
    Pending().erase(it);
    int err = 0;
    if (ferror(f) || fflush(f) != 0)
    {
        // a short write (full card) shows here or at fclose; errno may be stale, so only a write error is believed
        const int e = errno;
        err = e == ENOSPC || e == EDQUOT || e == EIO || e == EFBIG || e == EROFS ? e : EIO;
    }
    else if (fsync(fileno(f)) != 0 && (errno == EIO || errno == ENOSPC || errno == EDQUOT))
    {
        err = errno; // flushed to the card, or it failed to; other errors mean "no fsync here" and are not a failure
    }
    if (fclose(f) != 0 && !err)
    {
        err = errno ? errno : EIO;
    }
    if (!err && rename(w.tmp.c_str(), w.final.c_str()) != 0)
    {
        err = errno;
    }
    if (err)
    {
        fprintf(stderr, "cannot write %s: %s\n", w.final.c_str(), strerror(err));
        unlink(w.tmp.c_str());
        errno = err;
        return EOF;
    }
    return 0;
}

// At start-up: a save that is too short to be complete (a half-written file from before the atomic write, a copy that was
// cut off) makes every later start end with "Fatal Error 15". Move such a file aside as <name>.bad (the game then makes a
// fresh one) and say so in the log; remove temporary files that an interrupted write left behind.
void gta2_port_check_saves()
{
    const std::string dir = NormalisePath("player");
    DIR* d = opendir(dir.c_str());
    if (!d)
    {
        return;
    }
    std::vector<std::string> names;
    while (dirent* e = readdir(d))
    {
        names.push_back(e->d_name);
    }
    closedir(d);
    for (const std::string& n : names)
    {
        const std::string low = Lowered(n);
        const std::string full = dir + "/" + n;
        if (low.size() > 4 && low.compare(low.size() - 4, 4, ".tmp") == 0)
        {
            unlink(full.c_str());
            continue;
        }
        long expected = 0;
        if (low.compare(0, 7, "plyslot") == 0 && low.size() > 4 && low.compare(low.size() - 4, 4, ".dat") == 0)
        {
            expected = 126;
        }
        else if (low == "hiscores.hsc")
        {
            expected = 3264;
        }
        struct stat st;
        if (expected && stat(full.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size < expected)
        {
            const std::string bad = full + ".bad";
            if (rename(full.c_str(), bad.c_str()) == 0)
            {
                fprintf(stderr, "%s is %ld bytes (a complete file has %ld): moved aside as %s, the game starts a new one\n", full.c_str(),
                        static_cast<long>(st.st_size), expected, bad.c_str());
            }
            else
            {
                fprintf(stderr, "%s is %ld bytes (a complete file has %ld) and cannot be moved aside: %s\n", full.c_str(),
                        static_cast<long>(st.st_size), expected, strerror(errno));
            }
        }
    }
}

int gta2_remove(const char* path)
{
    return remove(NormalisePath(path).c_str());
}

// fgetc is linked as __wrap_fgetc (-Wl,--wrap=fgetc). The engine's keyboard-layout reader loops on fgetc without looking
// for the end of the file and writes what it reads into a 16-character buffer, so an empty or cut-off keyboard/ENG_KB.cfg
// made it spin for ever and smash the stack. No legitimate reader asks for a character after the end twice, let alone
// eight times: stop with a message that names the file. Exit code 26 is the engine's "end of file in text string".
int __real_fgetc(FILE* f);
int __wrap_fgetc(FILE* f)
{
    static FILE* last = nullptr;
    static int eofs = 0;
    const int c = __real_fgetc(f);
    if (f != last)
    {
        last = f;
        eofs = 0;
    }
    if (c != EOF)
    {
        eofs = 0;
        return c;
    }
    if (++eofs > 8)
    {
        auto it = ReadNames().find(f);
        fprintf(stderr, "Fatal Error 26: the file %s ends too early (empty, cut off or damaged): copy it again from your game\n",
                it != ReadNames().end() ? it->second.c_str() : "(unknown)");
        exit(26); // through atexit: SDL_Quit gives the screen back
    }
    return c;
}

// Path normalisation for other port layers (e.g. audio streams).
const char* gta2_port_normalise_path(const char* path)
{
    static std::string last;
    last = NormalisePath(path);
    return last.c_str();
}

// Monotonic milliseconds. With GTA2PORT_FAKECLOCK=<fps> (headless tests) time only advances when the front end
// calls gta2_port_advance_clock(), once per presented frame, so a scripted run is deterministic.
static double gClockOffset = 0;
static double gFakeMs = 0;
static int gFakeClock = -1;
double gta2_port_now_ms()
{
    if (gFakeClock < 0)
    {
        const char* e = getenv("GTA2PORT_FAKECLOCK");
        gFakeClock = e && atoi(e) > 0 ? atoi(e) : 0;
    }
    if (gFakeClock)
    {
        return gFakeMs;
    }
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1.0e6 + gClockOffset;
}
void gta2_port_advance_clock()
{
    if (gFakeClock > 0)
    {
        gFakeMs += 1000.0 / gFakeClock;
    }
}
int gta2_port_fake_clock()
{
    gta2_port_now_ms();
    return gFakeClock;
}

// The game reads the x86 time-stamp counter for its profiler and CPU-speed
// estimate. A 1 GHz counter derived from the monotonic clock serves both.
unsigned long long gta2_port_rdtsc()
{
    return static_cast<unsigned long long>(gta2_port_now_ms() * 1.0e6);
}

} // extern "C"

int _stat(const char* path, struct _stat* st)
{
    return stat(NormalisePath(path).c_str(), st);
}

// _findfirst/_findnext/_findclose over the real filesystem, case-insensitive like Win32.
namespace
{
bool WildMatchCI(const char* p, const char* s)
{
    for (; *p; ++p)
    {
        if (*p == '*')
        {
            while (p[1] == '*')
            {
                ++p;
            }
            for (const char* t = s;; ++t)
            {
                if (WildMatchCI(p + 1, t))
                {
                    return true;
                }
                if (!*t)
                {
                    return false;
                }
            }
        }
        if (!*s || (*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*s)))
        {
            return false;
        }
        ++s;
    }
    return !*s;
}

struct FindState
{
    std::vector<std::string> names;
    std::string dir;
    size_t next = 0;
};

void FillFindData(const FindState& fs, const std::string& name, _finddata_t* data)
{
    memset(data, 0, sizeof(*data));
    strncpy(data->name, name.c_str(), sizeof(data->name) - 1);
    struct stat st;
    const std::string full = fs.dir.empty() ? name : fs.dir + "/" + name;
    if (stat(full.c_str(), &st) == 0)
    {
        data->size = static_cast<unsigned long>(st.st_size);
        data->time_write = st.st_mtime;
        data->attrib = S_ISDIR(st.st_mode) ? _A_SUBDIR : _A_NORMAL;
    }
}
} // namespace

extern "C" intptr_t _findfirst(const char* pattern, struct _finddata_t* data)
{
    const std::string norm = NormalisePath(pattern);
    auto* fs = new FindState();
    const size_t slash = norm.rfind('/');
    fs->dir = slash == std::string::npos ? "" : norm.substr(0, slash);
    const std::string mask = slash == std::string::npos ? norm : norm.substr(slash + 1);
    if (DIR* d = opendir(fs->dir.empty() ? "." : fs->dir.c_str()))
    {
        while (dirent* e = readdir(d))
        {
            if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && WildMatchCI(mask.c_str(), e->d_name))
            {
                fs->names.push_back(e->d_name);
            }
        }
        closedir(d);
    }
    if (fs->names.empty())
    {
        delete fs;
        return -1;
    }
    FillFindData(*fs, fs->names[fs->next++], data);
    return reinterpret_cast<intptr_t>(fs);
}

extern "C" int _findnext(intptr_t handle, struct _finddata_t* data)
{
    auto* fs = reinterpret_cast<FindState*>(handle);
    if (!fs || fs->next >= fs->names.size())
    {
        return -1;
    }
    FillFindData(*fs, fs->names[fs->next++], data);
    return 0;
}

extern "C" int _findclose(intptr_t handle)
{
    delete reinterpret_cast<FindState*>(handle);
    return 0;
}

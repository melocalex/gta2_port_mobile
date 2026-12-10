/* gta2live: host-side viewer for the GTA2 mipsel build that runs under qemu-user in Docker (original code, local use).
 *
 * The guest (GTA2PORT_LIVE=1) writes every presented frame as raw RGB565 (640x480 = 614400 bytes) to its stdout and reads
 * 2-byte pad events from its stdin: [1 = down | 0 = up, pad button 0..13] (UP DOWN LEFT RIGHT A B X Y L R L2 R2 SELECT
 * START), [x, 255] = quit. This program starts the guest command given after "--", shows the frames in an SDL 1.2 window
 * (sdl12-compat on the Mac) and turns host keys into pad events, using the layout of build/PLAY.md.
 *
 *   gta2live [-s scale] [-b frames] -- <command ...>
 *   -s N       window scale (nearest neighbour), default 1
 *   -b N       benchmark: no window; read N frames, print frame rate and bandwidth, send a few test key events, exit
 *
 * Keys: arrows = D-pad, X = A (enter/exit car), Z = B (attack), S = X (jump/handbrake), A = Y, Q = L (previous weapon),
 * W = R (next weapon), E = L2, R = R2, Right Shift = SELECT (menu back), Return = START (pause), Esc = quit.
 */
#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define FW 640
#define FH 480
#define FRAME_BYTES (FW * FH * 2)

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static pid_t spawn_guest(char *const argv[], int *to_child, int *from_child)
{
    int in[2], out[2];
    if (pipe(in) || pipe(out))
    {
        perror("pipe");
        exit(1);
    }
    const pid_t pid = fork();
    if (pid < 0)
    {
        perror("fork");
        exit(1);
    }
    if (pid == 0)
    {
        dup2(in[0], 0);
        dup2(out[1], 1);
        close(in[0]);
        close(in[1]);
        close(out[0]);
        close(out[1]);
        execvp(argv[0], argv);
        perror("exec");
        _exit(127);
    }
    close(in[0]);
    close(out[1]);
    *to_child = in[1];
    *from_child = out[0];
    return pid;
}

static void send_pad(int fd, int down, int button)
{
    unsigned char ev[2] = {(unsigned char)down, (unsigned char)button};
    if (write(fd, ev, 2) < 0 && errno != EPIPE)
    {
        perror("write");
    }
}

static int key_to_pad(SDLKey k)
{
    switch (k)
    {
        case SDLK_UP: return 0;
        case SDLK_DOWN: return 1;
        case SDLK_LEFT: return 2;
        case SDLK_RIGHT: return 3;
        case SDLK_x: return 4;  /* A */
        case SDLK_z: return 5;  /* B */
        case SDLK_s: return 6;  /* X */
        case SDLK_a: return 7;  /* Y */
        case SDLK_q: return 8;  /* L */
        case SDLK_w: return 9;  /* R */
        case SDLK_e: return 10; /* L2 */
        case SDLK_r: return 11; /* R2 */
        case SDLK_RSHIFT: return 12;
        case SDLK_RETURN: return 13;
        default: return -1;
    }
}

/* read exactly one frame; returns 1 ok, 0 eof/error. Keeps polling the window events while waiting is not needed here:
 * frames arrive at least a few times a second, and reads are non-blocking-friendly through poll(). */
struct Reader
{
    unsigned char buf[FRAME_BYTES];
    size_t have;
};

/* returns number of complete frames consumed this call (0 or more), -1 on eof */
static int pump(int fd, struct Reader *r, int timeout_ms, int *new_frame)
{
    struct pollfd p = {fd, POLLIN, 0};
    int frames = 0;
    *new_frame = 0;
    if (poll(&p, 1, timeout_ms) <= 0)
    {
        return 0;
    }
    for (;;)
    {
        const ssize_t n = read(fd, r->buf + r->have, FRAME_BYTES - r->have);
        if (n == 0)
        {
            return -1;
        }
        if (n < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            return frames;
        }
        r->have += (size_t)n;
        if (r->have == FRAME_BYTES)
        {
            r->have = 0;
            ++frames;
            *new_frame = 1;
            /* more data right behind it? keep draining so we show the newest frame */
            struct pollfd q = {fd, POLLIN, 0};
            if (poll(&q, 1, 0) <= 0)
            {
                return frames;
            }
        }
        else
        {
            struct pollfd q = {fd, POLLIN, 0};
            if (poll(&q, 1, timeout_ms > 0 ? timeout_ms : 1) <= 0)
            {
                return frames;
            }
        }
    }
}

int main(int argc, char **argv)
{
    int scale = 1, bench = 0, i = 1;
    for (; i < argc; ++i)
    {
        if (!strcmp(argv[i], "--"))
        {
            ++i;
            break;
        }
        if (!strcmp(argv[i], "-s") && i + 1 < argc)
        {
            scale = atoi(argv[++i]);
        }
        else if (!strcmp(argv[i], "-b") && i + 1 < argc)
        {
            bench = atoi(argv[++i]);
        }
    }
    if (i >= argc || scale < 1 || scale > 4)
    {
        fprintf(stderr, "usage: gta2live [-s 1..4] [-b frames] -- command ...\n");
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    int to_child, from_child;
    const double t_start = now();
    const pid_t pid = spawn_guest(&argv[i], &to_child, &from_child);
    struct Reader *rd = calloc(1, sizeof(*rd));

    SDL_Surface *screen = NULL;
    if (!bench)
    {
        if (SDL_Init(SDL_INIT_VIDEO) < 0)
        {
            fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
            return 1;
        }
        screen = SDL_SetVideoMode(FW * scale, FH * scale, 16, SDL_SWSURFACE);
        if (!screen)
        {
            fprintf(stderr, "SDL_SetVideoMode failed: %s\n", SDL_GetError());
            return 1;
        }
        SDL_WM_SetCaption("GTA2 (mipsel under qemu-user) - waiting for the first frame", NULL);
    }

    long received = 0, shown = 0, last_count = 0;
    double t_first = 0, t_mark = now(), t_bench0 = 0;
    long bench0 = 0;
    int quit = 0, eof = 0;
    while (!quit && !eof)
    {
        int nf = 0;
        const int got = pump(from_child, rd, 8, &nf);
        if (got < 0)
        {
            eof = 1;
        }
        else if (got > 0)
        {
            received += got;
            if (!t_first)
            {
                t_first = now();
                fprintf(stderr, "first frame after %.1f s (guest start-up included)\n", t_first - t_start);
            }
            if (screen && nf)
            {
                SDL_LockSurface(screen);
                for (int y = 0; y < FH * scale; ++y)
                {
                    const unsigned short *src = (const unsigned short *)(rd->buf + (y / scale) * FW * 2);
                    unsigned short *dst = (unsigned short *)((unsigned char *)screen->pixels + y * screen->pitch);
                    if (scale == 1)
                    {
                        memcpy(dst, src, FW * 2);
                    }
                    else
                    {
                        for (int x = 0; x < FW * scale; ++x)
                        {
                            dst[x] = src[x / scale];
                        }
                    }
                }
                SDL_UnlockSurface(screen);
                SDL_Flip(screen);
                ++shown;
            }
        }
        if (screen)
        {
            SDL_Event e;
            while (SDL_PollEvent(&e))
            {
                if (e.type == SDL_QUIT)
                {
                    quit = 1;
                }
                else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP)
                {
                    if (e.key.keysym.sym == SDLK_ESCAPE && e.type == SDL_KEYDOWN)
                    {
                        quit = 1;
                    }
                    const int b = key_to_pad(e.key.keysym.sym);
                    if (b >= 0)
                    {
                        send_pad(to_child, e.type == SDL_KEYDOWN, b);
                    }
                }
            }
            const double t = now();
            if (t - t_mark >= 1.0)
            {
                char title[128];
                snprintf(title, sizeof(title), "GTA2 (mipsel under qemu-user): %.1f frames/s from the guest", (received - last_count) / (t - t_mark));
                SDL_WM_SetCaption(title, NULL);
                last_count = received;
                t_mark = t;
            }
        }
        if (bench && received >= 30 && !t_bench0)
        {
            t_bench0 = now();
            bench0 = received;
            send_pad(to_child, 1, 4); /* A down, as a test of the input path */
            send_pad(to_child, 0, 4);
        }
        if (bench && received >= bench)
        {
            quit = 1;
        }
    }
    const double t_end = now();
    if (bench && t_bench0)
    {
        const double fps = (received - bench0) / (t_end - t_bench0);
        printf("bench: %ld frames in %.2f s after warm-up = %.1f frames/s, %.1f MB/s through the pipe (frame %d bytes); start-up to first frame %.1f s\n",
               received - bench0, t_end - t_bench0, fps, fps * FRAME_BYTES / 1e6, FRAME_BYTES, t_first - t_start);
    }
    send_pad(to_child, 0, 255);
    close(to_child);
    close(from_child);
    kill(pid, SIGTERM);
    waitpid(pid, NULL, 0);
    if (screen)
    {
        SDL_Quit();
    }
    return 0;
}

// Path layer test: resolves Windows-style paths against a real directory. Usage: path_test <root> then paths on stdin.
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <io.h>
extern "C" const char* gta2_port_normalise_path(const char* path);
int main(int argc, char** argv)
{
    if (argc > 1 && chdir(argv[1]) != 0)
    {
        return 2;
    }
    char line[512];
    while (fgets(line, sizeof(line), stdin))
    {
        line[strcspn(line, "\n")] = 0;
        printf("%-34s -> %s\n", line, gta2_port_normalise_path(line));
        struct _finddata_t fd;
        const intptr_t h = _findfirst(line, &fd);
        printf("    _findfirst: %s%s\n", h == -1 ? "NOT FOUND" : "found ", h == -1 ? "" : fd.name);
    }
    return 0;
}

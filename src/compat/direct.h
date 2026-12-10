/* Adapted from gta2-browser (https://github.com/M1sterMo/gta2-browser, commit ad4cb1a), port/core/compat/direct.h.
 * MIT License, Copyright (c) 2026 M1sterMo: see src/compat/LICENSE.gta2-browser. Modified for the mipsel / SDL 1.2 port. */
#pragma once
#include <unistd.h>
#define _getcwd getcwd
#define _chdir chdir

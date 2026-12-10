/* Adapted from gta2-browser (https://github.com/M1sterMo/gta2-browser, commit ad4cb1a), port/core/compat/tchar.h.
 * MIT License, Copyright (c) 2026 M1sterMo: see src/compat/LICENSE.gta2-browser. Modified for the mipsel / SDL 1.2 port. */
#pragma once
typedef char TCHAR_compat;
#define _T(x) x
#define _TEXT(x) x
#define _tcslen strlen
#define _tcscpy strcpy

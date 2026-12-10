// The last few Win32/COM calls the single-player game still makes (original code).
#include <stdio.h>
#include <string.h>
#include <windows.h>

#include "types.hpp"
#ifndef CC
#define CC
#endif

extern "C" {

// The game checks drive letters for its music CD; the port maps "c:\gtaudio" to data/GTAudio (crt_compat.cpp),
// so no drive is a CD-ROM here.
UINT GetDriveTypeA(LPCSTR)
{
    return 3; // DRIVE_FIXED
}

LPSTR lstrcatA(LPSTR a, LPCSTR b)
{
    return strcat(a, b);
}

// wide -> narrow code page conversion for the debug name strings only (Latin-1 range)
int WideCharToMultiByte(UINT, DWORD, LPCWSTR src, int srcLen, LPSTR dst, int dstLen, LPCSTR, LPBOOL)
{
    int n = 0;
    for (int i = 0; srcLen < 0 ? src[i] != 0 || i == 0 : i < srcLen; ++i)
    {
        if (dst && n < dstLen)
        {
            dst[n] = static_cast<char>(src[i] < 0x100 ? src[i] : '?');
        }
        ++n;
        if (srcLen < 0 && src[i] == 0)
        {
            break;
        }
    }
    if (srcLen < 0 && dst && n > 0 && n <= dstLen)
    {
        dst[n - 1] = 0;
    }
    return n;
}

// DirectMusic / DirectPlay probes: no COM classes exist on this platform
HRESULT CoCreateInstance(REFCLSID, void*, DWORD, REFIID, LPVOID* out)
{
    if (out)
    {
        *out = nullptr;
    }
    return static_cast<HRESULT>(0x80040154); // REGDB_E_CLASSNOTREG
}

} // extern "C"

// ImGui debug overlay (ImGuiDebug.cpp is not compiled): hooked into d3ddll's begin-scene callback, which this
// renderer does not export, so it is never called; the symbol only has to exist.
void CC ImGuiDebugDraw()
{
}

/* Adapted from gta2-browser (https://github.com/M1sterMo/gta2-browser, commit ad4cb1a), port/core/compat/VC98/Include/DPLAY.H.
 * MIT License, Copyright (c) 2026 M1sterMo: see src/compat/LICENSE.gta2-browser. Modified for the mipsel / SDL 1.2 port. */
/* DirectPlay data types referenced by NetPlay.hpp (public layouts). The
 * DirectPlay transport itself is excluded from the browser build (D02);
 * co-op uses WebRTC instead (D11). */
#pragma once
#include <windows.h>
typedef DWORD DPID, *LPDPID;
typedef struct DPSESSIONDESC2
{
    DWORD dwSize, dwFlags;
    GUID guidInstance, guidApplication;
    DWORD dwMaxPlayers, dwCurrentPlayers;
    union { LPWSTR lpszSessionName; LPSTR lpszSessionNameA; };
    union { LPWSTR lpszPassword; LPSTR lpszPasswordA; };
    DWORD dwReserved1, dwReserved2, dwUser1, dwUser2, dwUser3, dwUser4;
} DPSESSIONDESC2, *LPDPSESSIONDESC2;
typedef struct DPNAME
{
    DWORD dwSize, dwFlags;
    union { LPWSTR lpszShortName; LPSTR lpszShortNameA; };
    union { LPWSTR lpszLongName; LPSTR lpszLongNameA; };
} DPNAME, *LPDPNAME;
typedef struct DPCOMPORTADDRESS { DWORD dwComPort, dwBaudRate, dwStopBits, dwParity, dwFlowControl; } DPCOMPORTADDRESS;
typedef struct DPMSG_ADDPLAYERTOGROUP { DWORD dwType; DPID dpIdGroup, dpIdPlayer; } DPMSG_ADDPLAYERTOGROUP;
struct IDirectPlay3;
struct IDirectPlayLobby2;
typedef IDirectPlay3 *LPDIRECTPLAY3A;
typedef IDirectPlayLobby2 *LPDIRECTPLAYLOBBY2A;

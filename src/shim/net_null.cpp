// Single-player network stand-in (original code; the list of functions follows gta2-browser's net_web.cpp, MIT,
// (c) 2026 M1sterMo, where each one is documented). gta2_re's NetPlay.cpp (DirectPlay) and Network_20324.cpp (the
// lobby dialogs) are not compiled; this answers "no network session" to every call the game makes.
#include "NetPlay.hpp"
#include "Network_20324.hpp"

DEFINE_GLOBAL(NetPlay, gNetPlay_7071E8, 0x7071E8);

static char_type gNoMap[1] = {0};

NetPlay::NetPlay()
{
    field_8F0_disabled = 1;
}

NetPlay::~NetPlay()
{
}

s32 NetPlay::SetProtoAndConnection_51DAE0(GUID*, Connection_Unknown*)
{
    return 0;
}
s32 NetPlay::InitializeConnection_51E5C0()
{
    return 0;
}
void NetPlay::Disconnect_520D10()
{
    field_8F0_disabled = 1;
}
s32 NetPlay::DeletePlayerFromGroup_521000(u32)
{
    return 0;
}
void NetPlay::GetPlayerName_521100(wchar_t* Destination, u32)
{
    Destination[0] = 0;
}
void NetPlay::SetExitGameCallBack_521330(s32, Game_0x40*)
{
}
s32 NetPlay::GetMaxPlayers_521350()
{
    return 1;
}
bool NetPlay::WaitForPlayersSync_5213E0()
{
    return false;
}
s32 NetPlay::SendToPlayer_521630(Network_8*, s32, char_type)
{
    return 0;
}
char_type NetPlay::ReceiveGameMessage_521890(Network_8*, s32*, u32*)
{
    return 0;
}
void NetPlay::SendToAll_521B20(Network_8*)
{
}
s32 NetPlay::SendKeepAlive_521D20()
{
    return 0;
}
s32 NetPlay::SendGiveUp_521DB0(s32)
{
    return 0;
}

Network_20324::Network_20324()
{
}
Network_20324::~Network_20324()
{
}
s32 Network_20324::ShowNetworkUiBlocking_519BD0(HINSTANCE)
{
    return 0;
}
s32 __stdcall Network_20324::cb_FillSessionList_519D30(Network_20324*, Network_NameList*)
{
    return 0;
}
void Network_20324::CopyGameSettings_51C7F0(NetworkGameSettings* pSettings)
{
    memset(pSettings, 0, sizeof(*pSettings));
}
char_type* Network_20324::GetMapName_51CA10()
{
    return gNoMap;
}
char_type* Network_20324::GetMapStyName_51CA50()
{
    return gNoMap;
}
char_type* Network_20324::GetMapScrName_51CA90()
{
    return gNoMap;
}

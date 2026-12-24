/* MCI 播放后端。 */
#include "player.h"
#include <mmsystem.h>

static DWORD MciCmd(const WCHAR *cmd)
{
    return mciSendStringW(cmd, NULL, 0, NULL);
}

static DWORD MciAsk(const WCHAR *cmd, WCHAR *out, int outLen)
{
    ZeroMem(out, outLen * (int)sizeof(WCHAR));
    return mciSendStringW(cmd, out, (UINT)outLen, NULL);
}

void PlayerInit(Player *p)
{
    ZeroMem(p, sizeof(Player));
    p->volume = 100;
    p->lastVol = 60;
}

void PlayerDone(Player *p)
{
    PlayerClose(p);
}

static BOOL OpenWith(Player *p, const WCHAR *path, const WCHAR *type)
{
    WCHAR cmd[MAX_PATH + 96];
    WcsCpy(cmd, L"open \"");
    WcsCat(cmd, path);
    WcsCat(cmd, L"\" type ");
    WcsCat(cmd, type);
    WcsCat(cmd, L" alias cmmusic");
    if (MciCmd(cmd) != 0) return FALSE;
    MciCmd(L"set cmmusic time format milliseconds");
    p->open = 1;
    p->started = 0;
    WcsCpy(p->path, path);
    PlayerSetVolume(p, p->volume);
    return TRUE;
}

BOOL PlayerOpen(Player *p, const WCHAR *path)
{
    if (path == NULL || path[0] == 0) return FALSE;
    PlayerClose(p);
    if (OpenWith(p, path, L"mpegvideo")) return TRUE;
    return OpenWith(p, path, L"waveaudio");
}

void PlayerClose(Player *p)
{
    if (p->open)
    {
        MciCmd(L"stop cmmusic");
        MciCmd(L"close cmmusic");
        p->open = 0;
    }
    p->started = 0;
}

void PlayerPlay(Player *p)
{
    if (!p->open) return;
    MciCmd(L"play cmmusic");
    p->started = 1;
}

void PlayerPause(Player *p)
{
    if (p->open) MciCmd(L"pause cmmusic");
}

void PlayerToggle(Player *p)
{
    if (!p->open) return;
    if (PlayerMode(p) == PLAYER_PLAYING) PlayerPause(p);
    else PlayerPlay(p);
}

void PlayerStop(Player *p)
{
    if (!p->open) return;
    MciCmd(L"stop cmmusic");
    p->started = 0;
}

void PlayerSeek(Player *p, int ms)
{
    WCHAR cmd[64];
    WCHAR num[16];
    int wasPlaying;
    if (!p->open || ms < 0) return;
    wasPlaying = (PlayerMode(p) == PLAYER_PLAYING);
    WcsCpy(cmd, L"seek cmmusic to ");
    IntToW(ms, num);
    WcsCat(cmd, num);
    MciCmd(cmd);
    if (wasPlaying) PlayerPlay(p);
}

int PlayerLength(Player *p)
{
    WCHAR out[64];
    if (!p->open) return 0;
    if (MciAsk(L"status cmmusic length", out, 64) != 0) return 0;
    return AtoiW(out);
}

int PlayerPosition(Player *p)
{
    WCHAR out[64];
    if (!p->open) return 0;
    if (MciAsk(L"status cmmusic position", out, 64) != 0) return 0;
    return AtoiW(out);
}

int PlayerMode(Player *p)
{
    WCHAR out[64];
    if (!p->open) return PLAYER_STOPPED;
    if (MciAsk(L"status cmmusic mode", out, 64) != 0) return PLAYER_OTHER;
    if (WcsCmpI(out, L"playing") == 0) return PLAYER_PLAYING;
    if (WcsCmpI(out, L"paused") == 0) return PLAYER_PAUSED;
    if (WcsCmpI(out, L"stopped") == 0) return PLAYER_STOPPED;
    return PLAYER_OTHER;
}

static void SetVolumeRaw(Player *p, int pct)
{
    WCHAR cmd[64];
    WCHAR num[16];
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    if (!p->open) return;
    IntToW(pct * 10, num);
    WcsCpy(cmd, L"setaudio cmmusic volume to ");
    WcsCat(cmd, num);
    MciCmd(cmd);
}

void PlayerSetVolume(Player *p, int pct)
{
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    p->volume = pct;
    if (pct > 0) p->lastVol = pct;
    SetVolumeRaw(p, pct);
}

void PlayerSetVolumeSilent(Player *p, int pct)
{
    SetVolumeRaw(p, pct);
}

void PlayerMuteToggle(Player *p)
{
    if (p->volume > 0)
    {
        p->lastVol = p->volume;
        PlayerSetVolume(p, 0);
    }
    else
    {
        PlayerSetVolume(p, p->lastVol > 0 ? p->lastVol : 60);
    }
}

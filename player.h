#ifndef PLAYER_H
#define PLAYER_H

#include "base.h"

#define PLAYER_STOPPED 0
#define PLAYER_PLAYING 1
#define PLAYER_PAUSED  2
#define PLAYER_OTHER   3

typedef struct
{
    int open;
    int started;
    int volume;
    int lastVol;
    WCHAR path[MAX_PATH];
} Player;

void PlayerInit(Player *p);
void PlayerDone(Player *p);
BOOL PlayerOpen(Player *p, const WCHAR *path);
void PlayerClose(Player *p);
void PlayerPlay(Player *p);
void PlayerPause(Player *p);
void PlayerToggle(Player *p);
void PlayerStop(Player *p);
void PlayerSeek(Player *p, int ms);
int  PlayerLength(Player *p);
int  PlayerPosition(Player *p);
int  PlayerMode(Player *p);
void PlayerSetVolume(Player *p, int pct);
void PlayerSetVolumeSilent(Player *p, int pct);  /* 只改 MCI 音量，不改用户音量值 */
void PlayerMuteToggle(Player *p);

#endif

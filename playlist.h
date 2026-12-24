#ifndef PLAYLIST_H
#define PLAYLIST_H

#include "base.h"

/* 动态扩容：初始 256，每次翻倍；上限仅用于防止病态内存增长。 */
#define PL_CAP_INIT  256
#define PL_CAP_MAX   262144

typedef struct
{
    int count;
    int capacity;
    WCHAR **items;
} Playlist;

void PlaylistInit(Playlist *pl);
void PlaylistDone(Playlist *pl);
void PlaylistSort(Playlist *pl);
int  PlaylistScanDir(Playlist *pl, const WCHAR *dir);
int  PlaylistAddUnique(Playlist *pl, const WCHAR *path); /* 导入 M3U 时避免与已有曲目重复 */

#endif

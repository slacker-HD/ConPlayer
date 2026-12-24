#ifndef LYRICS_DL_H
#define LYRICS_DL_H

#include "base.h"

#define LRC_DL_IDLE    0
#define LRC_DL_RUNNING 1
#define LRC_DL_READY   2   /* 候选歌词已获取到内存，等待用户确认后保存 */
#define LRC_DL_OK      3   /* 已确认保存到歌词目录 */
#define LRC_DL_FAIL    4

#define LRC_DL_MAX 6       /* 搜索结果最多展示的候选数 */

typedef struct
{
    DWORDLONG id;
    int  score;
    WCHAR name[128];
    WCHAR artist[128];
    WCHAR sourceTag[16];   /* 原文 / 翻译 / 逐字 */
    char *text;            /* UTF-8 歌词，MemAlloc */
    int   len;
} LyricCand;

/* 两阶段下载：Fetch 只把多条候选取到内存并展示，用户选中并确认后 Save 才写文件。 */
typedef struct
{
    volatile LONG state;
    HANDLE hThread;
    WCHAR track[MAX_PATH];       /* 目标曲目完整路径 */
    WCHAR lrcDir[MAX_PATH];      /* 确认后保存到的歌词目录 */
    WCHAR msg[160];
    int count;                   /* 实际候选数 */
    int selected;                /* 当前选中的候选下标，主线程维护 */
    /* Fetch 线程写候选，主线程仅在 state==READY 后读取 */
    LyricCand cands[LRC_DL_MAX];
} LyricsDl;

void LyricsDl_Init(LyricsDl *d);
void LyricsDl_Done(LyricsDl *d);
BOOL LyricsDl_Fetch(LyricsDl *d, const WCHAR *track, const WCHAR *lrcDir);
BOOL LyricsDl_Save(LyricsDl *d);
void LyricsDl_Cancel(LyricsDl *d);
int  LyricsDl_Poll(LyricsDl *d);
void LyricsDl_Select(LyricsDl *d, int index);  /* 夹取到 [0,count) */

#endif

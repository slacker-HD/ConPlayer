#ifndef WIKI_H
#define WIKI_H

#include "base.h"

#define WIKI_IDLE    0
#define WIKI_LOADING 1
#define WIKI_READY   2
#define WIKI_FAIL    3

#define WIKI_NAME_MAX 128       /* 歌手名最大 WCHAR 数 */
#define WIKI_DESC_MAX 4096      /* 简介文本最大 WCHAR 数 */
#define WIKI_TIMEOUT_MS 20000   /* 单次查询最长等待，超时直接判失败 */

typedef struct
{
    volatile LONG state;
    volatile LONG gen;           /* 查询代号，用于丢弃过期线程结果 */
    HANDLE hThread;
    DWORD startTick;             /* 本次查询起始时刻，用于超时兜底 */
    WCHAR artist[WIKI_NAME_MAX]; /* 本次查询的歌手名 */
    WCHAR desc[WIKI_DESC_MAX];   /* 百科简介 */
    WCHAR birthday[64];
    WCHAR birthplace[64];
    WCHAR constellation[32];
    WCHAR country[64];
    WCHAR alias[64];
    WCHAR similar[256];
} WikiInfo;

void Wiki_Init(WikiInfo *w);
void Wiki_Done(WikiInfo *w);
/* 启动后台查询；artist 为歌手名。返回 0 表示无法启动。 */
BOOL Wiki_Query(WikiInfo *w, const WCHAR *artist);
int  Wiki_Poll(WikiInfo *w);
void Wiki_Cancel(WikiInfo *w);

#endif

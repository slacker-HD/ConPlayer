#ifndef LRC_H
#define LRC_H

#include "base.h"

#define LRC_MAX_LINES 4096
/* 纯文本歌词（无时间戳）兜底时每行分配的伪时间戳间隔。 */
#define PLAIN_LRC_STEP_MS 4000

typedef struct
{
    int count;
    int timed;    /* 1=带时间戳的标准LRC（随时间滚动/卡拉OK）；0=纯文本兜底（静态列出） */
    int offsetMs; /* 用户会话内微调：渲染时把播放进度+此值再匹配歌词时间戳 */
    int *times;
    WCHAR **lines;
} Lrc;

void LrcInit(Lrc *l);
void LrcDone(Lrc *l);
BOOL LrcLoad(Lrc *l, const WCHAR *path);
int  LrcIndexAt(Lrc *l, int ms);

#endif

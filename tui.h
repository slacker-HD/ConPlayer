#ifndef TUI_H
#define TUI_H

#include "base.h"

#define KEY_NONE       0
#define KEY_UP         1001
#define KEY_DOWN       1002
#define KEY_LEFT       1003
#define KEY_RIGHT      1004
#define KEY_PGUP       1005
#define KEY_PGDN       1006
#define KEY_HOME       1007
#define KEY_END        1008
#define KEY_DELETE     1009
#define KEY_INFO_PGUP  1010
#define KEY_INFO_PGDN  1011
#define KEY_INFO_HOME  1012
#define KEY_INFO_END   1013
#define KEY_SHIFT_O    1014        /* Shift+O：追加导入 M3U（普通 O 为替换列表） */
#define KEY_MOUSE      1050
#define KEY_MOUSE_DBL  1051
#define KEY_MOUSE_DRAG 1052
#define KEY_MOUSE_UP   1053
#define KEY_WHEEL_UP   1054
#define KEY_WHEEL_DOWN 1055

#define C_BLACK      0
#define C_BLUE       FOREGROUND_BLUE
#define C_GREEN      FOREGROUND_GREEN
#define C_CYAN       (FOREGROUND_GREEN | FOREGROUND_BLUE)
#define C_YELLOW     (FOREGROUND_RED | FOREGROUND_GREEN)
#define C_WHITE      (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE)
#define C_BG_BLUE    BACKGROUND_BLUE
#define C_BG_YELLOW  (BACKGROUND_RED | BACKGROUND_GREEN)
#define C_BG_CYAN    (BACKGROUND_GREEN | BACKGROUND_BLUE)

#define ATTR_NORMAL   ((WORD)C_WHITE)
#define ATTR_BORDER   ((WORD)(C_CYAN | FOREGROUND_INTENSITY))
#define ATTR_TITLE    ((WORD)(C_CYAN | FOREGROUND_INTENSITY))
#define ATTR_INFO     ((WORD)C_GREEN)
#define ATTR_PROGRESS ((WORD)(C_YELLOW | FOREGROUND_INTENSITY))
#define ATTR_SEL      ((WORD)(C_BG_YELLOW | C_BLACK | FOREGROUND_INTENSITY))
/* 当前播放曲目：青底亮黄字，与黄底选中项区分，一眼看出正在播哪首 */
#define ATTR_PLAYING  ((WORD)(C_BG_CYAN | C_YELLOW | FOREGROUND_INTENSITY))
#define ATTR_LYRIC    ((WORD)(C_BG_BLUE | C_YELLOW | FOREGROUND_INTENSITY))
/* 歌词层次：当前句已唱/未唱、相邻句、较远句，用于卡拉OK式居中显示 */
#define ATTR_LYRIC_NEXT ((WORD)(C_WHITE | FOREGROUND_INTENSITY))
#define ATTR_LYRIC_NEAR ((WORD)(C_CYAN | FOREGROUND_INTENSITY))
#define ATTR_LYRIC_MID  ((WORD)C_WHITE)
#define ATTR_DIM      ((WORD)(C_BLUE | C_GREEN))
#define ATTR_BAR      ((WORD)(C_BG_BLUE | C_WHITE | FOREGROUND_INTENSITY))
#define ATTR_SEP      ((WORD)(C_BG_BLUE | C_CYAN | FOREGROUND_INTENSITY))
/* 信息区装饰：方括号小标签块（紧凑，不铺满整行） */
#define ATTR_INFOTAG  ((WORD)(C_BG_BLUE | C_YELLOW | FOREGROUND_INTENSITY)) /* 标签块：蓝底亮黄 */
#define ATTR_INFOVAL  ((WORD)(C_BG_CYAN | C_WHITE | FOREGROUND_INTENSITY)) /* 标签块：青底亮白 */

/* 宽字符续格：标记该列被前一个双宽字符占用，差异输出时跳过不写 */
#define TUI_CONT 0xFFFF

typedef struct
{
    WCHAR ch;
    WORD  attr;
} CELL;

typedef struct
{
    HANDLE hOut;
    HANDLE hIn;
    int cols;
    int rows;
    WORD oldAttr;
    DWORD oldMode;
    CONSOLE_CURSOR_INFO oldCursor;
    int cursorSaved;

    CELL *scr;       /* 上一次提交到屏幕的帧（影子缓冲） */
    CELL *cur;       /* 当前正在构造的帧 */
    int   cx, cy;    /* 逻辑光标（cur 内坐标） */
    WORD  cattr;     /* 当前绘制属性 */
    int   hasFrame;  /* 是否已成功提交过至少一帧 */
    int   mouseDown; /* 左键是否按住（用于识别拖动/释放） */
} TUI;

/* 一个 UTF-16 码元的显示宽度（CJK / 全角 = 2，其余 = 1） */
int TuiCharWidth(WCHAR ch);

int  TuiInit(TUI *t);
void TuiDone(TUI *t);
int  TuiResize(TUI *t);        /* 返回 1 表示尺寸变化，调用方需重画 */

void TuiBegin(TUI *t);         /* 开始新帧：整屏置空 */
void TuiBeginPartial(TUI *t);  /* 开始局部帧：以当前屏幕状态为底 */
void TuiInvalidate(TUI *t);    /* 作废影子帧：下一帧强制全量重写，清除任何残留 */
void TuiEnd(TUI *t);           /* 差异提交：只写变化的格子 */

void TuiGoto(TUI *t, int x, int y);
void TuiColor(TUI *t, WORD attr);
void TuiPrintAt(TUI *t, int x, int y, WORD attr, const WCHAR *s);
void TuiHLine(TUI *t, int x, int y, int len, WCHAR ch, WORD attr);
void TuiVLine(TUI *t, int x, int y, int len, WCHAR ch, WORD attr);
void TuiBox(TUI *t, int x, int y, int w, int h, WORD attr);
int  TuiPoll(TUI *t, int *key, int *mx, int *my);
int  TuiWait(TUI *t, int *key, int *mx, int *my);

#endif

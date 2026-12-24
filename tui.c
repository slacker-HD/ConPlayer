/* 控制台界面：按单元格差异刷新。
 * 绘制写入离屏缓冲区，TuiEnd 与上一帧比较后只输出变化段；画面静止时
 * 不产生控制台输出，因此不会闪烁。 */
#include "tui.h"

#define TUI_RUN_MAX 2048

int TuiCharWidth(WCHAR ch)
{
    if (ch >= 0x1100 &&
        (ch <= 0x115F || ch == 0x2329 || ch == 0x232A ||
         (ch >= 0x2E80 && ch <= 0xA4CF && ch != 0x303F) ||
         (ch >= 0xAC00 && ch <= 0xD7A3) ||
         (ch >= 0xF900 && ch <= 0xFAFF) ||
         (ch >= 0xFE10 && ch <= 0xFE19) ||
         (ch >= 0xFE30 && ch <= 0xFE6F) ||
         (ch >= 0xFF00 && ch <= 0xFF60) ||
         (ch >= 0xFFE0 && ch <= 0xFFE6) ||
         (ch >= 0x20000 && ch <= 0x3FFFD)))
        return 2;
    return 1;
}

static void ReadSize(TUI *t)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(t->hOut, &info)) return;
    t->cols = info.srWindow.Right - info.srWindow.Left + 1;
    t->rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    if (t->cols < 20) t->cols = 20;
    if (t->rows < 6) t->rows = 6;
}

static int AllocBuffers(TUI *t)
{
    int n = t->cols * t->rows;
    MemFree(t->scr);
    MemFree(t->cur);
    t->scr = (CELL *)MemAlloc(n * (int)sizeof(CELL));
    t->cur = (CELL *)MemAlloc(n * (int)sizeof(CELL));
    if (t->scr == NULL || t->cur == NULL)
    {
        MemFree(t->scr);
        MemFree(t->cur);
        t->scr = NULL;
        t->cur = NULL;
        return 0;
    }
    t->hasFrame = 0;   /* 新缓冲：首帧强制全画 */
    return 1;
}

int TuiInit(TUI *t)
{
    DWORD mode;

    ZeroMem(t, sizeof(TUI));
    t->hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    t->hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (t->hOut == INVALID_HANDLE_VALUE || t->hIn == INVALID_HANDLE_VALUE)
        return 0;

    ReadSize(t);

    {
        CONSOLE_SCREEN_BUFFER_INFO info;
        if (GetConsoleScreenBufferInfo(t->hOut, &info)) t->oldAttr = info.wAttributes;
    }

    if (GetConsoleCursorInfo(t->hOut, &t->oldCursor))
    {
        CONSOLE_CURSOR_INFO ci;
        ci.dwSize = t->oldCursor.dwSize;
        ci.bVisible = FALSE;
        SetConsoleCursorInfo(t->hOut, &ci);
        t->cursorSaved = 1;
    }

    if (GetConsoleMode(t->hIn, &t->oldMode))
    {
        mode = t->oldMode;
        mode |= ENABLE_EXTENDED_FLAGS;
        mode &= ~ENABLE_QUICK_EDIT_MODE;
        SetConsoleMode(t->hIn, mode);
    }

    if (!AllocBuffers(t)) return 0;
    return 1;
}

void TuiDone(TUI *t)
{
    if (t->cursorSaved)
        SetConsoleCursorInfo(t->hOut, &t->oldCursor);
    if (t->oldMode != 0)
        SetConsoleMode(t->hIn, t->oldMode);
    t->cursorSaved = 0;
    MemFree(t->scr);
    MemFree(t->cur);
    t->scr = NULL;
    t->cur = NULL;
}

int TuiResize(TUI *t)
{
    int oldCols = t->cols, oldRows = t->rows;
    ReadSize(t);
    if (t->cols == oldCols && t->rows == oldRows) return 0;
    AllocBuffers(t);
    return 1;
}

static void ResetCur(TUI *t)
{
    int i, n;
    if (t->cur == NULL) return;
    n = t->cols * t->rows;
    for (i = 0; i < n; i++)
    {
        t->cur[i].ch = L' ';
        t->cur[i].attr = t->oldAttr;
    }
    t->cx = 0;
    t->cy = 0;
    t->cattr = t->oldAttr;
}

void TuiBegin(TUI *t)
{
    ResetCur(t);
}

void TuiInvalidate(TUI *t)
{
    /* 让下一帧 TuiEnd 不做差异跳过，把每个格子（含空格）都重写一遍。
       用于局部帧弹窗/尺寸变化后影子帧可能与实际屏幕不一致时彻底清残留。 */
    t->hasFrame = 0;
}

void TuiBeginPartial(TUI *t)
{
    int n;
    if (t->cur == NULL || t->scr == NULL) return;
    n = t->cols * t->rows;
    memcpy(t->cur, t->scr, (size_t)n * sizeof(CELL));
    t->cx = 0;
    t->cy = 0;
    t->cattr = t->oldAttr;
}

static void CellPut(TUI *t, WCHAR ch, WORD attr)
{
    if (t->cur == NULL) return;
    if (t->cx >= 0 && t->cx < t->cols && t->cy >= 0 && t->cy < t->rows)
    {
        int idx = t->cy * t->cols + t->cx;
        t->cur[idx].ch = ch;
        t->cur[idx].attr = attr;
    }
    t->cx++;   /* 越界也推进，保持同行后续字符的相对位置 */
}

static void FramePrint(TUI *t, const WCHAR *s)
{
    int i;
    if (s == NULL) return;
    for (i = 0; s[i] != 0; i++)
    {
        CellPut(t, s[i], t->cattr);
        if (TuiCharWidth(s[i]) == 2)
            CellPut(t, (WCHAR)TUI_CONT, t->cattr);
    }
}

void TuiGoto(TUI *t, int x, int y)
{
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= t->cols) x = t->cols - 1;
    if (y >= t->rows) y = t->rows - 1;
    t->cx = x;
    t->cy = y;
}

void TuiColor(TUI *t, WORD attr)
{
    t->cattr = attr;
}

void TuiPrintAt(TUI *t, int x, int y, WORD attr, const WCHAR *s)
{
    TuiGoto(t, x, y);
    TuiColor(t, attr);
    FramePrint(t, s);
}

void TuiHLine(TUI *t, int x, int y, int len, WCHAR ch, WORD attr)
{
    WCHAR *line;
    int i;
    if (len <= 0) return;
    line = (WCHAR *)MemAlloc((len + 1) * (int)sizeof(WCHAR));
    if (line == NULL) return;
    for (i = 0; i < len; i++) line[i] = ch;
    line[len] = 0;
    TuiPrintAt(t, x, y, attr, line);
    MemFree(line);
}

void TuiVLine(TUI *t, int x, int y, int len, WCHAR ch, WORD attr)
{
    WCHAR s[2];
    int i;
    s[0] = ch;
    s[1] = 0;
    TuiColor(t, attr);
    for (i = 0; i < len; i++)
    {
        TuiGoto(t, x, y + i);
        FramePrint(t, s);
    }
}

void TuiBox(TUI *t, int x, int y, int w, int h, WORD attr)
{
    int ry;
    WORD bg;
    if (w < 2 || h < 2) return;
    /* 先清框内：局部帧(TuiBeginPartial)以主界面为底，不擦掉旧内容的话
       底层列表/歌词文字会透过弹窗显示（如歌词预览里混入曲目名）。 */
    bg = (WORD)(attr & (BACKGROUND_BLUE | BACKGROUND_GREEN |
                        BACKGROUND_RED | BACKGROUND_INTENSITY));
    for (ry = y + 1; ry < y + h - 1; ry++)
        TuiHLine(t, x + 1, ry, w - 2, L' ', bg);
    TuiHLine(t, x + 1, y, w - 2, (WCHAR)0x2500, attr);        /* ─ */
    TuiHLine(t, x + 1, y + h - 1, w - 2, (WCHAR)0x2500, attr);
    TuiVLine(t, x, y + 1, h - 2, (WCHAR)0x2502, attr);        /* │ */
    TuiVLine(t, x + w - 1, y + 1, h - 2, (WCHAR)0x2502, attr);
    TuiPrintAt(t, x, y, attr, L"\x250C");                     /* ┌ */
    TuiPrintAt(t, x + w - 1, y, attr, L"\x2510");             /* ┐ */
    TuiPrintAt(t, x, y + h - 1, attr, L"\x2514");             /* └ */
    TuiPrintAt(t, x + w - 1, y + h - 1, attr, L"\x2518");     /* ┘ */
}

/* 只把 cur 与 scr 的差异段写向控制台，随后提交 scr。 */
void TuiEnd(TUI *t)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    int left = 0, top = 0;
    int x, y;
    WCHAR run[TUI_RUN_MAX + 2];
    DWORD written;

    if (t->cur == NULL || t->scr == NULL) return;
    if (GetConsoleScreenBufferInfo(t->hOut, &info))
    {
        left = info.srWindow.Left;
        top = info.srWindow.Top;
    }

    for (y = 0; y < t->rows; y++)
    {
        int base = y * t->cols;
        x = 0;
        while (x < t->cols)
        {
            int idx = base + x;
            int end, n = 0;
            WORD attr;
            COORD pos;

            /* 宽字符的第二列：由前一个字符输出时自动占位，跳过。
               同时同步影子帧，避免该格永远被判定为差异。 */
            if (t->cur[idx].ch == (WCHAR)TUI_CONT)
            {
                t->scr[idx] = t->cur[idx];
                x++;
                continue;
            }
            if (t->hasFrame &&
                t->cur[idx].ch == t->scr[idx].ch &&
                t->cur[idx].attr == t->scr[idx].attr)
            {
                x++;
                continue;
            }

            /* 收集同属性的连续差异段，一次 WriteConsole 写出。
               遇到 TUI_CONT 必须断段：CONT 不占 run 的物理位，若跨过去继续
               收集，后续字符会被连续写到 Windows 控制台而向左错位（表现为
               宽字符后文字断裂/重叠）。从 CONT 之后另起一段即可对齐。 */
            attr = t->cur[idx].attr;
            end = x;
            while (end < t->cols)
            {
                int j = base + end;
                CELL *cj = &t->cur[j];
                CELL *sj = &t->scr[j];
                if (cj->ch == (WCHAR)TUI_CONT) break;
                if (n >= TUI_RUN_MAX) break;
                if (cj->attr != attr) break;
                if (t->hasFrame && cj->ch == sj->ch && cj->attr == sj->attr) break;
                run[n++] = cj->ch;
                end++;
            }
            if (n > 0)
            {
                pos.X = (SHORT)(left + x);
                pos.Y = (SHORT)(top + y);
                SetConsoleCursorPosition(t->hOut, pos);
                SetConsoleTextAttribute(t->hOut, attr);
                WriteConsoleW(t->hOut, run, (DWORD)n, &written, NULL);
            }
            while (x < end)
            {
                t->scr[base + x] = t->cur[base + x];
                x++;
            }
        }
    }
    t->hasFrame = 1;
}

int TuiPoll(TUI *t, int *key, int *mx, int *my)
{
    INPUT_RECORD ir;
    DWORD num = 0;

    if (key != NULL) *key = KEY_NONE;
    if (!PeekConsoleInputW(t->hIn, &ir, 1, &num) || num == 0) return 0;
    ReadConsoleInputW(t->hIn, &ir, 1, &num);
    if (ir.EventType == WINDOW_BUFFER_SIZE_EVENT)
    {
        TuiResize(t);
        return 0;
    }
    if (ir.EventType == KEY_EVENT)
    {
        KEY_EVENT_RECORD *k = &ir.Event.KeyEvent;
        WORD vk;
        WCHAR ch;
        if (!k->bKeyDown) return 0;
        vk = k->wVirtualKeyCode;
        ch = k->uChar.UnicodeChar;
        if (vk == VK_UP) { if (key) *key = KEY_UP; return 1; }
        if (vk == VK_DOWN) { if (key) *key = KEY_DOWN; return 1; }
        if (vk == VK_LEFT) { if (key) *key = KEY_LEFT; return 1; }
        if (vk == VK_RIGHT) { if (key) *key = KEY_RIGHT; return 1; }
        /* Shift 版本留给信息页滚动简介；不带 Shift 仍是列表翻页/首末曲 */
        if (vk == VK_PRIOR)
        {
            if (key) *key = (k->dwControlKeyState & SHIFT_PRESSED) ? KEY_INFO_PGUP : KEY_PGUP;
            return 1;
        }
        if (vk == VK_NEXT)
        {
            if (key) *key = (k->dwControlKeyState & SHIFT_PRESSED) ? KEY_INFO_PGDN : KEY_PGDN;
            return 1;
        }
        if (vk == VK_HOME)
        {
            if (key) *key = (k->dwControlKeyState & SHIFT_PRESSED) ? KEY_INFO_HOME : KEY_HOME;
            return 1;
        }
        if (vk == VK_END)
        {
            if (key) *key = (k->dwControlKeyState & SHIFT_PRESSED) ? KEY_INFO_END : KEY_END;
            return 1;
        }
        if (vk == VK_DELETE) { if (key) *key = KEY_DELETE; return 1; }
        if (ch != 0)
        {
            int keyCode = (int)ch;
            /* 中文输入法下标点会变成全角，归一化到半角以便快捷键匹配。
               FF01..FF5E 是完整全角 ASCII 区，偏移 FEE0 即对应半角；
               U+3002(。)是中文句号→'.'，U+3010/3011(【】)→方括号。 */
            if (keyCode >= 0xFF01 && keyCode <= 0xFF5E) keyCode -= 0xFEE0;
            else if (keyCode == 0x3002) keyCode = '.';
            else if (keyCode == 0x3010) keyCode = '[';
            else if (keyCode == 0x3011) keyCode = ']';
            if (keyCode == 'O' && (k->dwControlKeyState & SHIFT_PRESSED))
                keyCode = KEY_SHIFT_O;
            if (key) *key = keyCode;
            return 1;
        }
        if (vk == VK_RETURN) { if (key) *key = 13; return 1; }
        if (vk == VK_BACK) { if (key) *key = 8; return 1; }
        if (vk == VK_ESCAPE) { if (key) *key = 27; return 1; }
        return 0;
    }
    if (ir.EventType == MOUSE_EVENT)
    {
        MOUSE_EVENT_RECORD *m = &ir.Event.MouseEvent;
        CONSOLE_SCREEN_BUFFER_INFO info;
        int left = 0, top = 0;
        int down = (m->dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED) != 0;
        DWORD flags = m->dwEventFlags;

        if (GetConsoleScreenBufferInfo(t->hOut, &info))
        {
            left = info.srWindow.Left;
            top = info.srWindow.Top;
        }
        if (mx) *mx = (int)m->dwMousePosition.X - left;
        if (my) *my = (int)m->dwMousePosition.Y - top;

        /* 滚轮：dwButtonState 高位为有符号滚动量，正=向上、负=向下。
           水平滚轮忽略；滚轮不当作左右键，避免误触发拖动/释放。 */
        if (flags & MOUSE_WHEELED)
        {
            short delta = (short)HIWORD(m->dwButtonState);
            if (key) *key = (delta > 0) ? KEY_WHEEL_UP : KEY_WHEEL_DOWN;
            return 1;
        }
        if (flags & MOUSE_HWHEELED) return 0;

        if (flags & DOUBLE_CLICK)
        {
            t->mouseDown = 1;
            if (key) *key = KEY_MOUSE_DBL;
            return 1;
        }
        if (down)
        {
            if (flags & MOUSE_MOVED)
            {
                /* 按住左键移动 = 拖动 */
                t->mouseDown = 1;
                if (key) *key = KEY_MOUSE_DRAG;
                return 1;
            }
            /* 新的一次按下 */
            t->mouseDown = 1;
            if (key) *key = KEY_MOUSE;
            return 1;
        }
        /* 左键位消失：若之前按住，则本次是释放 */
        if (t->mouseDown)
        {
            t->mouseDown = 0;
            if (key) *key = KEY_MOUSE_UP;
            return 1;
        }
    }
    return 0;
}

int TuiWait(TUI *t, int *key, int *mx, int *my)
{
    for (;;)
    {
        if (TuiPoll(t, key, mx, my)) return 1;
        TuiResize(t);
        Sleep(20);
    }
}

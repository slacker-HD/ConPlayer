/* ConPlayer - 控制台 TUI 渲染与弹窗。 */
#include "app.h"
#include "version.h"
#include "lang.h"

/* 画信息标签并记录命中矩形：label 含首尾方括号，命中区取整块文字。
   窄窗口放不下时 DrawTag 返回原 col，w=0 表示不参与鼠标响应。 */
static int DrawInfoTag(App *a, TUI *t, int idx, int col, int y, int innerW, const WCHAR *text)
{
    int w = DispWidth(text);
    int next = DrawTag(t, col, y, innerW, text);
    a->infoTags[idx].x = col;
    a->infoTags[idx].w = (next > col) ? w : 0;
    return next;
}

static void DrawLyricLine(TUI *t, int x, int y, int maxCols,
                          const WCHAR *text, int isCur, double ratio, WORD attr)
{
    WCHAR seg[512];
    int used, cutUsed, i, n;

    if (text == NULL || text[0] == 0) return;
    TruncCpy(seg, text, maxCols);
    n = WcsLen(seg);
    if (n <= 0) return;

    if (!isCur)
    {
        TuiPrintAt(t, x, y, attr, seg);
        return;
    }

    /* 计算唱到第几个字符：按显示列宽比例推进 */
    used = 0;
    for (i = 0; i < n; i++) used += TuiCharWidth(seg[i]);
    cutUsed = (int)(used * ratio);
    if (cutUsed < 0) cutUsed = 0;

    used = 0;
    for (i = 0; i < n; i++)
    {
        int w = TuiCharWidth(seg[i]);
        WCHAR one[2];
        one[0] = seg[i];
        one[1] = 0;
        TuiPrintAt(t, x + used, y,
                   used < cutUsed ? ATTR_LYRIC : ATTR_LYRIC_NEXT, one);
        used += w;
    }
}

/* 进度条文本与几何：渲染和鼠标点击共用，避免两处算法漂移。 */
void ProgressText(int pos, int len, WCHAR *status)
{
    WCHAR tm[32], total[32];
    FormatTime(pos, tm);
    FormatTime(len, total);
    WcsCpy(status, L"[");
    WcsCat(status, tm);
    WcsCatCh(status, L'/');
    WcsCat(status, total);
    WcsCatCh(status, L']');
}

void ProgressGeom(App *a, const WCHAR *status, int *xOut, int *bwOut)
{
    int innerW = a->tui.cols - 2;
    int bw = innerW - DispWidth(status) - 4;
    if (bw < 8) bw = 8;
    *xOut = 2;                 /* x0(1) + 2：从 '[' 后一格开始 */
    *bwOut = bw;
}

/* 由列表区可用列宽反算分隔线所在的百分比，供拖动时更新 splitPct。
   列表内容从 x0=1 开始、到分隔线前一格结束，故可用列 = sepX - 2。 */
int SepToPct(App *a, int sepX)
{
    int innerW = a->tui.cols - 2;
    int pct;
    if (innerW <= 0) return a->splitPct;
    pct = (sepX - 2) * 100 / innerW;
    if (pct < 10) pct = 10;
    if (pct > 90) pct = 90;
    return pct;
}

/* 状态栏内容：搜索态 > 临时消息 > 默认键位串 */
static void StatusLine1(App *a, WCHAR *line1, const WCHAR *fallback)
{
    if (a->searching)
    {
        WcsCpy(line1, UI(SEARCH_TAG));
        WcsCat(line1, a->search);
        WcsCat(line1, UI(SEARCH_EDIT_HINT));
    }
    else if (a->msgTick > GetTickCount())
        WcsCpy(line1, a->msg);
    else
        WcsCpy(line1, fallback);
}

static const WCHAR *PickBar(const WCHAR **levels, int count, int avail)
{
    int i;
    for (i = 0; i < count; i++)
        if (DispWidth(levels[i]) <= avail) return levels[i];
    return levels[count - 1];   /* 都放不下时用最短档，由 BarLine 截断兜底 */
}

static void Layout(App *a)
{
    int W = a->tui.cols, H = a->tui.rows;
    int innerW = W - 2;
    int minList = 16, minLrc = 20;   /* 两侧最小内容列，拖动/缩放时都遵守 */
    int lo, hi, sepX, pct = a->splitPct;

    if (pct < 10) pct = 10;
    if (pct > 90) pct = 90;
    /* 分隔线列 = 1(左边框) + 列表内容列 + 1；列表内容列按百分比取整 */
    sepX = 1 + 1 + innerW * pct / 100;
    /* clamp：列表至少 minList 列、歌词至少 minLrc 列 */
    lo = 2 + minList;
    hi = W - 2 - minLrc;
    if (hi < lo) hi = lo;            /* 极窄窗口：退化为中点 */
    if (sepX < lo) sepX = lo;
    if (sepX > hi) sepX = hi;

    a->listW = sepX;
    a->listY = 5;
    a->listH = H - 6;
    if (a->listH < 1) a->listH = 1;
    a->lrcX = sepX + 1;
    a->lrcW = W - sepX - 3;
    if (a->lrcW < 1) a->lrcW = 1;
}

/* 极窄窗口降级：只显示标题、曲名与退出提示，避免框线计算越界 */
static void RenderNarrow(App *a, int W, int H)
{
    TUI *t = &a->tui;
    WCHAR buf[MAX_PATH], tmp[MAX_PATH + 4];
    TuiPrintAt(t, 0, 0, ATTR_BAR, L" ConPlayer ");
    if (a->player.open) PathName(a->player.path, buf, MAX_PATH);
    else WcsCpy(buf, UI(NOT_PLAYING));
    TruncCpy(tmp, buf, W - 2);
    TuiPrintAt(t, 1, 1, ATTR_INFO, tmp);
    TuiPrintAt(t, 0, H - 1, ATTR_BAR, UI(QUIT_NARROW));
}

/* 顶栏：边框线统一青色，标题文字保持白字，右侧版本/日期/周几/时钟 */
static void RenderTopBar(App *a, int W, int right)
{
    TUI *t = &a->tui;
    WCHAR clock[96];
    int titleEnd, gap;
    TuiHLine(t, 0, 0, W, (WCHAR)0x2500, ATTR_SEP);          /* ─ */
    TuiPrintAt(t, 0, 0, ATTR_SEP, L"\x250C");               /* ┌ */
    TuiPrintAt(t, right, 0, ATTR_SEP, L"\x2510");           /* ┐ */
    TuiPrintAt(t, 2, 0, ATTR_BAR, UI(APP_TITLE));
    titleEnd = 2 + DispWidth(UI(APP_TITLE));
    gap = 2;   /* 标题与时钟至少留两列，避免贴字 */
    FormatClock(clock, 1);
    /* 放不下完整时钟则退化为纯时间；仍放不下则整段隐藏 */
    if (titleEnd + gap + DispWidth(clock) > right)
        FormatClock(clock, 0);
    if (titleEnd + gap + DispWidth(clock) <= right)
        TuiPrintAt(t, right - 1 - DispWidth(clock), 0, ATTR_BAR, clock);
}

/* 左右外框：蓝底青字，与顶栏/底栏连成一圈同色边框 */
static void RenderFrame(App *a, int H, int right)
{
    TUI *t = &a->tui;
    TuiVLine(t, 0, 1, H - 2, (WCHAR)0x2502, ATTR_SEP);   /* │ */
    TuiVLine(t, right, 1, H - 2, (WCHAR)0x2502, ATTR_SEP);
}

/* 曲目名：[曲目] 小标签块 + 亮字曲名，与蓝边框留一列黑底间隔 */
static void RenderTrack(App *a, int x1, int innerW)
{
    TUI *t = &a->tui;
    WCHAR buf[MAX_PATH], tmp[MAX_PATH + 4];
    TuiPrintAt(t, x1, 1, ATTR_INFOTAG, UI(TAG_TRACK));
    if (a->player.open) PathName(a->player.path, buf, MAX_PATH);
    else WcsCpy(buf, UI(NOT_PLAYING));
    TruncCpy(tmp, buf, innerW - 9);
    TuiPrintAt(t, x1 + 7, 1, ATTR_TITLE, tmp);
}

/* 进度条：整块填充 + 时间 */
static void RenderProgress(App *a, int x0, int pos)
{
    TUI *t = &a->tui;
    WCHAR status[160];
    int len, pct, x, bw, filled;
    len = a->player.open ? PlayerLength(&a->player) : 0;
    pct = (len > 0) ? pos * 100 / len : 0;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    ProgressText(pos, len, status);
    ProgressGeom(a, status, &x, &bw);
    TuiPrintAt(t, x0, 2, ATTR_BORDER, L" [");
    filled = bw * pct / 100;
    TuiHLine(t, x, 2, filled, (WCHAR)0x2588, ATTR_PROGRESS);
    TuiHLine(t, x + filled, 2, bw - filled, (WCHAR)0x2591, ATTR_PROGRESS);
    TuiPrintAt(t, x + bw, 2, ATTR_BORDER, L"]");
    TuiPrintAt(t, x + bw + 2, 2, ATTR_INFOVAL, status);
}

/* 状态行：所有"是否开启型"功能集中显示；窄窗口放不下的标签由 DrawTag 省略 */
static void RenderInfoTags(App *a, int x1, int innerW)
{
    TUI *t = &a->tui;
    WCHAR tmp[MAX_PATH + 4], status[160];
    int col = x1;

    /* 播放控制：上一首 / 播放暂停 / 下一首，与键盘 , / 空格 / . 同义 */
    WcsCpy(status, UI(TAG_PREV));
    col = DrawInfoTag(a, t, ITAG_PREV, col, 3, innerW, status);
    WcsCpy(status, (a->player.open && PlayerMode(&a->player) == PLAYER_PLAYING)
                   ? UI(TAG_PAUSE) : UI(TAG_PLAY));
    col = DrawInfoTag(a, t, ITAG_PLAY, col, 3, innerW, status);
    WcsCpy(status, UI(TAG_NEXT));
    col = DrawInfoTag(a, t, ITAG_NEXT, col, 3, innerW, status);

    if (a->player.volume == 0)
        WcsCpy(status, UI(TAG_VOL_MUTE));
    else
    {
        IntToW(a->player.volume, tmp);
        WcsCpy(status, UI(TAG_VOL)); WcsCat(status, tmp); WcsCat(status, L"%]");
    }
    col = DrawInfoTag(a, t, ITAG_VOL, col, 3, innerW, status);

    WcsCpy(status, UI(TAG_MODE));
    WcsCat(status, LangText(LANG_MODE_SINGLE + a->mode));
    WcsCatCh(status, L']');
    col = DrawInfoTag(a, t, ITAG_MODE, col, 3, innerW, status);

    WcsCpy(status, UI(TAG_AUTOPLAY)); WcsCat(status, a->autoResume ? UI(TAG_ON) : UI(TAG_OFF));
    col = DrawInfoTag(a, t, ITAG_AUTO, col, 3, innerW, status);

    WcsCpy(status, UI(TAG_FADE)); WcsCat(status, a->fade ? UI(TAG_ON) : UI(TAG_OFF));
    col = DrawInfoTag(a, t, ITAG_FADE, col, 3, innerW, status);

    WcsCpy(status, UI(TAG_SLEEP));
    if (a->sleepUntil != 0)
    {
        DWORD left = (a->sleepUntil > GetTickCount()) ?
                     (a->sleepUntil - GetTickCount()) : 0;
        FormatTime((int)left, tmp);
        WcsCat(status, tmp);
    }
    else WcsCat(status, UI(SLEEP_OFF));
    WcsCatCh(status, L']');
    col = DrawInfoTag(a, t, ITAG_SLEEP, col, 3, innerW, status);

    WcsCpy(status, UI(TAG_VIEW));
    WcsCat(status, a->viewMode == VIEW_FAV ? UI(VIEW_FAV_TAG) :
                   (a->viewMode == VIEW_RECENT ? UI(VIEW_RECENT_TAG) : UI(VIEW_ALL_TAG)));
    DrawInfoTag(a, t, ITAG_VIEW, col, 3, innerW, status);
}

/* 列表头 / 歌词头：嵌在分隔线里，所有框线统一青字 */
static void RenderHeaders(App *a, int x0, int right, int innerW,
                          int sepX, int listW, int lyricX)
{
    TUI *t = &a->tui;
    WCHAR buf[MAX_PATH], tmp[MAX_PATH + 4], status[160];
    TuiHLine(t, x0, 4, innerW, (WCHAR)0x2500, ATTR_BORDER);
    TuiPrintAt(t, 0, 4, ATTR_SEP, L"\x251C");               /* ├ */
    TuiPrintAt(t, sepX, 4, ATTR_BORDER, L"\x252C");         /* ┬ */
    TuiPrintAt(t, right, 4, ATTR_SEP, L"\x2524");           /* ┤ */
    WcsCpy(status, UI(PLAYLIST_HEAD));
    IntToW(ViewCount(a), tmp);
    WcsCat(status, tmp);
    if (a->viewIdx != NULL)
    {
        WcsCat(status, L"/");
        IntToW(a->pl.count, tmp);
        WcsCat(status, tmp);
    }
    WcsCatCh(status, L')');
    if (a->viewMode == VIEW_FAV) WcsCat(status, UI(VIEW_FAV_HEAD));
    else if (a->viewMode == VIEW_RECENT) WcsCat(status, UI(VIEW_RECENT_HEAD));
    if (a->search[0] != 0)
    {
        WcsCat(status, a->searching ? UI(SEARCH_INPUT) : UI(SEARCH_COLON));
        WcsCat(status, a->search);
        WcsCatCh(status, L']');
    }
    TruncCpy(buf, status, listW - 2);
    TuiPrintAt(t, x0 + 1, 4, a->searching ? ATTR_SEL : ATTR_TITLE, buf);
    WcsCpy(tmp, a->infoView ? UI(META_HEAD) : UI(LYRICS_HEAD));
    if (!a->infoView && a->lrc.offsetMs != 0)
    {
        WcsCat(tmp, UI(LRC_OFFSET));
        FormatOffset(a->lrc.offsetMs, buf);
        WcsCat(tmp, buf);
        WcsCatCh(tmp, L's');
        WcsCatCh(tmp, L']');
    }
    TuiPrintAt(t, lyricX, 4, ATTR_TITLE, tmp);
}

/* 列表内容 + 主体竖分隔线：导航走过滤视图，选中项仍是真实索引 */
static void RenderList(App *a, int x0, int bodyTop, int bodyH, int listW, int sepX)
{
    TUI *t = &a->tui;
    WCHAR buf[MAX_PATH], tmp[MAX_PATH + 4];
    int visible = bodyH, vpos, i, idx;
    vpos = ViewPos(a, a->sel);
    if (vpos >= 0)
    {
        if (vpos < a->listTop) a->listTop = vpos;
        if (vpos >= a->listTop + visible) a->listTop = vpos - visible + 1;
    }
    if (a->listTop < 0) a->listTop = 0;
    for (i = 0; i < visible; i++)
    {
        int isPlaying;
        idx = ViewReal(a, a->listTop + i);
        buf[0] = 0;
        if (idx >= 0 && idx < a->pl.count)
        {
            PathName(a->pl.items[idx], buf, MAX_PATH);
            tmp[0] = FavContains(a, a->pl.items[idx]) ? L'*' : L' ';
            tmp[1] = L' ';
            TruncCpy(tmp + 2, buf, listW - 3 > 0 ? listW - 3 : 1);
        }
        else tmp[0] = 0;
        /* 当前播放曲目用青底高亮（播放状态优先于选中态） */
        isPlaying = a->player.open && idx >= 0 &&
                    WcsCmpI(a->player.path, a->pl.items[idx]) == 0;
        TuiPrintAt(t, x0, bodyTop + i,
                   isPlaying ? ATTR_PLAYING :
                   ((idx == a->sel && idx >= 0) ? ATTR_SEL : ATTR_NORMAL), tmp);
    }
    if (ViewCount(a) == 0)
    {
        if (a->viewMode == VIEW_FAV && a->search[0] == 0)
            TuiPrintAt(t, x0, bodyTop, ATTR_DIM, UI(NO_FAV));
        else if (a->viewMode == VIEW_RECENT && a->search[0] == 0)
            TuiPrintAt(t, x0, bodyTop, ATTR_DIM, UI(NO_RECENT));
        else if (a->search[0] != 0)
            TuiPrintAt(t, x0, bodyTop, ATTR_DIM, UI(NO_MATCH));
        else
            TuiPrintAt(t, x0, bodyTop, ATTR_DIM, UI(ADD_DIR_HINT));
    }
    TuiVLine(t, sepX, bodyTop, bodyH, (WCHAR)0x2502, ATTR_BORDER);
}

/* 曲目信息面板：与歌词共用区域，逐行显示标签:值。
   标签先补空格到固定列再写冒号，保证不同长度标签的冒号与值都对齐。 */
#define META_LABEL_COLS 10          /* 标签区显示列宽（中文按 2 列计） */
#define META_VALUE_COL  (META_LABEL_COLS + 2)  /* 冒号 + 1 空格后，值起点 */

static void MetaRow(TUI *t, int x, int y, int w,
                    const WCHAR *label, const WCHAR *value)
{
    WCHAR line[MAX_PATH + 32];
    int lw = DispWidth(label);
    WcsCpy(line, label);
    while (lw < META_LABEL_COLS) { WcsCatCh(line, L' '); lw++; }  /* 先补空格再写冒号，冒号对齐 */
    WcsCatCh(line, L':');
    WcsCatCh(line, L' ');
    WcsCat(line, value);
    TruncCpy(line, line, w - 1);
    TuiPrintAt(t, x, y, ATTR_NORMAL, line);
}

/* 按显示列宽把长文本折成多行，供简介区滚动显示。返回总行数。 */
#define INFO_LINES_MAX 256
static int WrapText(const WCHAR *src, int cols, WCHAR lines[INFO_LINES_MAX][512])
{
    int count = 0, i = 0;
    if (src == NULL || src[0] == 0 || cols <= 1) return 0;
    while (src[i] != 0 && count < INFO_LINES_MAX)
    {
        int used = 0, n = 0;
        /* 行首跳过 CR/LF/空格；控制符绝不写进输出行（CR 会让控制台回车覆盖整行） */
        while (src[i] == L'\r' || src[i] == L'\n' || src[i] == L' ') i++;
        if (src[i] == 0) break;
        while (src[i] != 0 && src[i] != L'\r' && src[i] != L'\n' &&
               used + TuiCharWidth(src[i]) <= cols && n < 511)
        {
            lines[count][n++] = src[i];
            used += TuiCharWidth(src[i]);
            i++;
        }
        lines[count][n] = 0;
        count++;
    }
    return count;
}

/* 标签 + 已折好的多行值：首行带标签，续行缩进对齐到内容列。 */
static void MetaWrapped(TUI *t, int x, int y, int w,
                        const WCHAR *label, WCHAR lines[][512], int total)
{
    WCHAR line[512];
    int lw = DispWidth(label), indent = META_VALUE_COL, i, k;
    if (total <= 0) return;

    WcsCpy(line, label);
    while (lw < META_LABEL_COLS) { WcsCatCh(line, L' '); lw++; }
    WcsCatCh(line, L':');
    WcsCatCh(line, L' ');
    WcsCat(line, lines[0]);
    TruncCpy(line, line, w - 1);
    TuiPrintAt(t, x, y, ATTR_NORMAL, line);

    for (i = 1; i < total; i++)
    {
        WcsCpy(line, L"");
        for (k = 0; k < indent; k++) WcsCatCh(line, L' ');
        WcsCat(line, lines[i]);
        TruncCpy(line, line, w - 1);
        TuiPrintAt(t, x, y + i, ATTR_NORMAL, line);
    }
}

static void RenderTrackInfo(App *a, int lyricX, int lyricW,
                            int bodyTop, int bodyH, int sepX, int right)
{
    TUI *t = &a->tui;
    TrackMeta *m = &a->meta;
    WikiInfo *wk = &a->wiki;
    int row = 0, i;

    if (m->file[0] == 0)
    {
        TuiPrintAt(t, lyricX, bodyTop, ATTR_DIM, UI(META_EMPTY));
        return;
    }

    /* --- 本地元数据（紧凑区） --- */
    MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(META_TITLE),
            m->title[0] ? m->title : UI(META_UNKNOWN));
    MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(META_ARTIST),
            m->artist[0] ? m->artist : UI(META_UNKNOWN));
    if (row + 3 >= bodyH) return;
    MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(META_ALBUM),
            m->album[0] ? m->album : UI(META_UNKNOWN));
    MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(META_YEAR),
            m->year[0] ? m->year : UI(META_UNKNOWN));
    MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(META_GENRE),
            m->genre[0] ? m->genre : UI(META_UNKNOWN));
    MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(META_TRACK),
            m->track[0] ? m->track : UI(META_UNKNOWN));

    /* --- 播放统计（当前曲目） --- */
    if (row + 2 < bodyH)
    {
        WCHAR num[32];
        IntToW(StatsCount(a, m->file), num);
        MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(STAT_PLAYS), num);
        MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(STAT_LAST),
                StatsLast(a, m->file));
    }

    /* --- 网络百科区 --- */
    if (row >= bodyH) return;
    /* 横线两端用连接符接入竖线，避免交点留缝：
       左端 sepX 接分隔竖线(青色)，右端 right 接右边框(蓝底) */
    TuiPrintAt(t, sepX, bodyTop + row, ATTR_BORDER, L"\x251C");    /* ├ */
    TuiHLine(t, lyricX, bodyTop + row, lyricW + 1, (WCHAR)0x2500, ATTR_BORDER);
    TuiPrintAt(t, right, bodyTop + row, ATTR_SEP, L"\x2524");      /* ┤ */
    row++;
    if (row >= bodyH) return;

    /* 查询中且简介尚未到达：提示放简介区底部，不占正文首行；
       若简介已到则直接显示，避免提示压住已查到的内容。 */
    if (wk->state == WIKI_LOADING && wk->desc[0] == 0)
    {
        TuiPrintAt(t, lyricX, bodyTop + bodyH - 1, ATTR_DIM, UI(WIKI_QUERYING));
        return;
    }
    if (wk->state != WIKI_READY && wk->state != WIKI_LOADING)
    {
        TuiPrintAt(t, lyricX, bodyTop + row, ATTR_DIM, UI(WIKI_FAIL));
        return;
    }

    /* 档案字段：每项独立一行、各用各的标签，避免标签与内容错配 */
    if (wk->birthday[0] && row < bodyH)
        MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(WIKI_BIRTH), wk->birthday);
    if (wk->birthplace[0] && row < bodyH)
        MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(WIKI_FROM), wk->birthplace);
    if (wk->country[0] && WcsCmpI(wk->country, wk->birthplace) != 0 && row < bodyH)
        MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(WIKI_COUNTRY), wk->country);
    if (wk->constellation[0] && row < bodyH)
        MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(WIKI_SIGN), wk->constellation);
    if (wk->alias[0] && row < bodyH)
        MetaRow(t, lyricX, bodyTop + row++, lyricW, UI(WIKI_ALIAS), wk->alias);
    /* 相似歌手：折行显示完整内容，缓存避免每帧重排 */
    if (wk->similar[0] && row < bodyH)
    {
        static WCHAR simLines[8][512];
        static LONG simGen = -1;
        static int simState = -1, simCols = -1, simTotal = 0;
        if (simGen != wk->gen || simState != wk->state || simCols != lyricW)
        {
            simTotal = WrapText(wk->similar, lyricW - 11, simLines);
            if (simTotal > 8) simTotal = 8;
            simGen = wk->gen;
            simState = wk->state;
            simCols = lyricW;
        }
        if (simTotal > 0)
        {
            MetaWrapped(t, lyricX, bodyTop + row, lyricW, UI(WIKI_SIMILAR), simLines, simTotal);
            row += simTotal;
        }
    }
    if (row >= bodyH) return;

    /* 简介：折行结果缓存，避免每帧重排整篇简介导致界面卡顿 */
    {
        static WCHAR lines[INFO_LINES_MAX][512];
        static LONG cachedGen = -1;
        static int cachedState = -1, cachedCols = -1, cachedTotal = 0;
        if (cachedGen != wk->gen || cachedState != wk->state || cachedCols != lyricW)
        {
            ZeroMem(lines, sizeof(lines));
            cachedTotal = WrapText(wk->desc, lyricW - 1, lines);
            cachedGen = wk->gen;
            cachedState = wk->state;
            cachedCols = lyricW;
        }
        {
            int total = cachedTotal;
            int maxScroll = total - (bodyH - row);
            int off = a->wikiScroll;
            if (off < 0) off = 0;
            if (off > maxScroll) off = maxScroll > 0 ? maxScroll : 0;
            /* 写回状态：否则向下滚时值无限增长，向上滚要先减掉超出部分才生效 */
            a->wikiScroll = off;
            for (i = 0; i < bodyH - row && off + i < total; i++)
                TuiPrintAt(t, lyricX, bodyTop + row + i, ATTR_LYRIC_MID, lines[off + i]);
        }
    }
}

/* 歌词内容：当前句垂直居中，逐字高亮；纯文本歌词静态列出不滚动 */
static void RenderLyrics(App *a, int lyricX, int lyricW,
                         int bodyTop, int bodyH, int pos)
{
    TUI *t = &a->tui;
    int visible = bodyH, i;
    if (a->lrc.count == 0)
    {
        /* 已设置歌词目录时提示按 L 联网找词，不再误导用户去按 R */
        TuiPrintAt(t, lyricX, bodyTop, ATTR_DIM,
                   a->lrcDir[0] != 0 ? UI(NO_LRC_DOWNLOAD) : UI(NO_LRC_HINT));
        return;
    }
    if (!a->lrc.timed)
    {
        WCHAR line[MAX_PATH];
        for (i = 0; i < visible && i < a->lrc.count; i++)
        {
            TruncCpy(line, a->lrc.lines[i], lyricW - 1);
            TuiPrintAt(t, lyricX, bodyTop + i, ATTR_LYRIC_MID, line);
        }
        return;
    }
    {
        int cur = a->lastLrc < 0 ? 0 : a->lastLrc;
        int half = visible / 2;
        int start = cur - half;
        int tCur, tNext, span, lyricPos;
        double ratio;
        if (start < 0) start = 0;
        if (start > a->lrc.count - visible) start = a->lrc.count - visible;
        if (start < 0) start = 0;

        lyricPos = pos + a->lrc.offsetMs;
        if (lyricPos < 0) lyricPos = 0;
        tCur = a->lrc.times[cur];
        tNext = (cur + 1 < a->lrc.count) ? a->lrc.times[cur + 1] : tCur + 4000;
        span = tNext - tCur;
        if (span <= 0) span = 4000;
        ratio = (double)(lyricPos - tCur) / (double)span;
        if (ratio < 0) ratio = 0;
        if (ratio > 1) ratio = 1;

        for (i = 0; i < visible; i++)
        {
            int dist, idx = start + i;
            WORD attr;
            if (idx < 0 || idx >= a->lrc.count) continue;
            dist = idx - cur;
            if (dist < 0) dist = -dist;
            if (dist == 0) attr = ATTR_LYRIC_NEAR;
            else if (dist == 1) attr = ATTR_LYRIC_NEAR;
            else if (dist <= 3) attr = ATTR_LYRIC_MID;
            else attr = ATTR_DIM;
            DrawLyricLine(t, lyricX, bodyTop + i, lyricW - 1,
                          a->lrc.lines[idx], idx == cur, ratio, attr);
        }
    }
}

/* 单行状态栏：只放常用键，按宽度选档，全部键位见 H 帮助。
   状态栏独占最后一行，横框线贴着文字，上方不再多画一排分隔线。 */
static void RenderStatusBar(App *a, int x0, int right, int innerW, int sepX, int H)
{
    TUI *t = &a->tui;
    WCHAR line[200];
    const WCHAR *lv[] = { UI(BAR1_FULL), UI(BAR1_MID),
                          UI(BAR1_SMALL), UI(BAR1_MIN) };

    (void)sepX;
    TuiHLine(t, x0, H - 1, innerW, (WCHAR)0x2500, ATTR_SEP);
    TuiPrintAt(t, 0, H - 1, ATTR_SEP, L"\x2514");        /* └ */
    TuiPrintAt(t, right, H - 1, ATTR_SEP, L"\x2518");    /* ┘ */

    StatusLine1(a, line, PickBar(lv, 4, innerW - 4));
    BarLine(t, x0 + 1, H - 1, innerW - 3, ATTR_BAR, line);
}

void Render(App *a)
{
    TUI *t = &a->tui;
    int W = t->cols, H = t->rows;
    int x0 = 1, right = W - 1, innerW = W - 2, x1 = x0 + 1;
    int sepX, listW, lyricX, lyricW, bodyTop, bodyH, pos;

    TuiBegin(t);
    ZeroMem(a->infoTags, sizeof(a->infoTags));   /* 未绘制的标签不参与命中 */

    if (W < 30 || H < 11)
    {
        RenderNarrow(a, W, H);
        TuiEnd(t);
        return;
    }

    Layout(a);
    sepX = a->listW;
    bodyTop = a->listY;
    bodyH = a->listH;
    lyricX = a->lrcX;
    lyricW = a->lrcW;
    listW = sepX - x0 - 1;
    pos = a->player.open ? PlayerPosition(&a->player) : 0;

    RenderTopBar(a, W, right);
    RenderFrame(a, H, right);
    RenderTrack(a, x1, innerW);
    RenderProgress(a, x0, pos);
    RenderInfoTags(a, x1, innerW);
    RenderHeaders(a, x0, right, innerW, sepX, listW, lyricX);
    RenderList(a, x0, bodyTop, bodyH, listW, sepX);
    if (a->infoView)
        RenderTrackInfo(a, lyricX, lyricW, bodyTop, bodyH, sepX, right);
    else
        RenderLyrics(a, lyricX, lyricW, bodyTop, bodyH, pos);
    RenderStatusBar(a, x0, right, innerW, sepX, H);
    TuiEnd(t);
}

BOOL Prompt(App *a, const WCHAR *label, WCHAR *out, int outLen)
{
    WCHAR input[MAX_PATH], line[160], blank[160];
    int n = 0, key, mx, my, i, y, maxIn;
    if (outLen < 2) return FALSE;
    maxIn = outLen - 1;
    if (maxIn > MAX_PATH - 1) maxIn = MAX_PATH - 1;
    input[0] = 0;
    for (i = 0; i < 150; i++) blank[i] = L' ';
    blank[150] = 0;
    y = a->tui.rows - 2;
    for (;;)
    {
        WcsCpy(line, label);
        WcsCat(line, input);
        TuiBeginPartial(&a->tui);
        TuiPrintAt(&a->tui, 0, y, ATTR_TITLE, blank);
        TruncCpy(line, line, a->tui.cols - 2);
        TuiPrintAt(&a->tui, 0, y, ATTR_TITLE, line);
        TuiEnd(&a->tui);
        TuiWait(&a->tui, &key, &mx, &my);
        if (key == 13) break;
        if (key == 27) return FALSE;
        if (key == 8 && n > 0) input[--n] = 0;
        else if (!IsNavKey(key) && key >= 32 && key < 65536 && n < maxIn)
            input[n++] = (WCHAR)key;
        else continue;
        input[n] = 0;
    }
    TuiBeginPartial(&a->tui);
    TuiPrintAt(&a->tui, 0, y, ATTR_NORMAL, blank);
    TuiEnd(&a->tui);
    WcsCpy(out, input);
    return n > 0;
}

/* 预览框内绘制歌词正文：去时间戳、跳空行，最多 maxRows 行。 */
static void DrawLyricPreviewText(TUI *t, int x, int y, int w,
                                 int maxRows, const char *text)
{
    const char *p, *lineStart;
    int row = y, shown = 0;

    p = text;
    lineStart = p;
    while (p != NULL && *p != 0 && shown < maxRows)
    {
        const char *seg;
        int segLen;
        if (*p == '\n' || *p == '\r')
        {
            seg = lineStart;
            segLen = (int)(p - lineStart);
            while (segLen > 0 && *seg == '[')
            {
                const char *q = seg + 1;
                int skip, k, allTag = 1;
                while (q < seg + segLen && *q != ']') q++;
                if (q >= seg + segLen) break;
                for (k = 1; k < q - seg; k++)
                {
                    char c = seg[k];
                    if (!((c >= '0' && c <= '9') || c == ':' || c == '.'))
                    { allTag = 0; break; }
                }
                if (!allTag) break;
                skip = (int)(q + 1 - seg);
                seg += skip;
                segLen -= skip;
            }
            while (segLen > 0 && (*seg == ' ' || *seg == '\t')) { seg++; segLen--; }
            if (segLen > 0 && seg[0] != '[')
            {
                char tmp[1024];
                int n = segLen;
                WCHAR line[512], trunc[512];
                if (n > 1023) n = 1023;
                memcpy(tmp, seg, n);
                tmp[n] = 0;
                line[0] = 0;
                if (MultiToWide(CP_UTF8, tmp, line, 512))
                {

                    TruncCpy(trunc, line, w - 4);
                    TuiPrintAt(t, x, row,
                               shown == 0 ? ATTR_LYRIC : ATTR_LYRIC_MID, trunc);
                    row++;
                    shown++;
                }
            }
            while (*p == '\n' || *p == '\r') p++;
            lineStart = p;
            continue;
        }
        p++;
    }
    if (p != NULL && *p == 0 && lineStart != p && shown < maxRows)
    {
        char tmp[1024];
        int n = (int)(p - lineStart);
        WCHAR line[512], trunc[512];
        if (n > 1023) n = 1023;
        memcpy(tmp, lineStart, n);
        tmp[n] = 0;
        line[0] = 0;
        if (MultiToWide(CP_UTF8, tmp, line, 512))
        {

            TruncCpy(trunc, line, w - 4);
            if (trunc[0] != 0) TuiPrintAt(t, x, row, ATTR_LYRIC_MID, trunc);
        }
    }
}

/* 预览候选歌词：列出所有候选，↑↓/滚轮/数字键切换，Enter 保存选中项，Esc 取消。
   用 TuiBeginPartial 叠在主界面上，关闭后下一帧 Render 会自然恢复。 */
/* 构造候选行文本："[序号/总数] 艺人 - 歌名 [来源]" 或列表项 "序号. 艺人 - 歌名" */
static void PreviewCandLine(WCHAR *line, const LyricsDl *d, int idx, int withCount, WCHAR *num)
{
    line[0] = 0;
    if (withCount)
    {
        IntToW(idx + 1, num);
        WcsCat(line, L" ["); WcsCat(line, num);
        WcsCat(line, L"/"); IntToW(d->count, num); WcsCat(line, num);
        WcsCat(line, L"] ");
    }
    else
    {
        IntToW(idx + 1, num);
        WcsCat(line, num);
        WcsCat(line, L". ");
    }
    if (d->cands[idx].artist[0] != 0)
    {
        WcsCat(line, d->cands[idx].artist);
        WcsCat(line, L" - ");
    }
    WcsCat(line, d->cands[idx].name);
    if (d->cands[idx].sourceTag[0] != 0)
    {
        WcsCat(line, L" [");
        WcsCat(line, d->cands[idx].sourceTag);
        WcsCat(line, L"]");
    }
}

/* 绘制预览框：标题、候选列表、歌词正文、底部提示 */
static void DrawPreview(App *a, int x, int y, int w, int h,
                        int sel, int top, int candRows, int lyricRows)
{
    TUI *t = &a->tui;
    LyricsDl *d = &a->lyricsDl;
    WCHAR line[300], titleLine[300], num[16];
    int i, row;

    TuiBeginPartial(t);
    TuiBox(t, x, y, w, h, ATTR_BORDER);
    TuiPrintAt(t, x + 2, y + 1, ATTR_TITLE, UI(LRC_PREVIEW_TITLE));

    PreviewCandLine(line, d, sel, 1, num);
    TruncCpy(titleLine, line, w - 4);
    TuiPrintAt(t, x + 2, y + 2, ATTR_INFO, titleLine);
    TuiHLine(t, x + 1, y + 3, w - 2, (WCHAR)0x2500, ATTR_BORDER);

    for (i = 0; i < candRows; i++)
    {
        int idx = top + i;
        PreviewCandLine(line, d, idx, 0, num);
        TruncCpy(titleLine, line, w - 4);
        TuiPrintAt(t, x + 2, y + 4 + i,
                   idx == sel ? ATTR_SEL : ATTR_LYRIC_MID, titleLine);
    }
    row = y + 4 + candRows;
    TuiHLine(t, x + 1, row, w - 2, (WCHAR)0x2500, ATTR_BORDER);
    DrawLyricPreviewText(t, x + 2, row + 1, w - 4, lyricRows,
                         d->cands[sel].text);
    TuiPrintAt(t, x + 2, y + h - 2, ATTR_LYRIC_NEAR, UI(LRC_PREVIEW_HINT));
    TuiEnd(t);
}

int ShowLyricPreview(App *a)
{
    LyricsDl *d = &a->lyricsDl;
    TUI *t = &a->tui;
    int w, h, x, y, key, mx, my, candRows, lyricRows, sel, top;
    int W = t->cols, H = t->rows;

    if (d->count <= 0) return 0;
    sel = d->selected;
    if (sel < 0 || sel >= d->count) sel = 0;
    top = 0;

    w = W - 4;
    if (w > 92) w = 92;
    h = H - 4;
    if (h > 24) h = 24;
    if (w < 40) w = 40;
    if (h < 14) h = 14;
    if (w > W - 2) w = W - 2;
    if (h > H - 2) h = H - 2;
    x = (W - w) / 2;
    y = (H - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    candRows = d->count;
    if (candRows > 6) candRows = 6;
    if (candRows > h - 11) candRows = h - 11;
    if (candRows < 1) candRows = 1;
    lyricRows = h - 7 - candRows;
    if (lyricRows < 0) lyricRows = 0;

    for (;;)
    {
        if (sel < top) top = sel;
        if (sel >= top + candRows) top = sel - candRows + 1;
        DrawPreview(a, x, y, w, h, sel, top, candRows, lyricRows);
        TuiWait(t, &key, &mx, &my);
        if (key == 13)
        {
            LyricsDl_Select(d, sel);
            return 1;
        }
        if (key == 27) return 0;
        if (key == KEY_UP || key == KEY_WHEEL_UP)
        {
            sel = (sel - 1 + d->count) % d->count;
            continue;
        }
        if (key == KEY_DOWN || key == KEY_WHEEL_DOWN)
        {
            sel = (sel + 1) % d->count;
            continue;
        }
        if (key == KEY_MOUSE && my >= y + 4 && my < y + 4 + candRows &&
            mx >= x + 2 && mx < x + w - 2)
        {
            int pick = top + (my - (y + 4));
            if (pick < d->count) { sel = pick; continue; }
        }
        if (key >= '1' && key <= '9')
        {
            int pick = key - '1';
            if (pick < d->count) { sel = pick; continue; }
        }
        return 0;
    }
}

/* 打开主页：动态加载 shell32.dll 调用 ShellExecuteW，避免静态引入 SHELL32 依赖，
   导入表仍只有 KERNEL32/WINMM。 */
static void OpenHomepage(void)
{
    typedef HINSTANCE (WINAPI *PFN_SHELL_EXECUTE)(HWND, const WCHAR *,
                                                  const WCHAR *, const WCHAR *,
                                                  const WCHAR *, int);
    HMODULE hShell = LoadLibraryW(L"shell32.dll");
    if (hShell == NULL) return;
    {
        PFN_SHELL_EXECUTE p = (PFN_SHELL_EXECUTE)GetProcAddress(hShell, "ShellExecuteW");
        if (p != NULL)
            p(NULL, L"open", APP_HOMEPAGE, NULL, NULL, 5);   /* 5 = SW_SHOW */
    }
    FreeLibrary(hShell);
}

/* 帮助框：两列显示全部快捷键，支持翻页与滚动 */
void ShowHelp(App *a)
{
    int count, key, mx, my, top = 0, maxTop, perPage, i, n, lang;
    int w, h, x, y, colW, leftX, rightX, y0;
    const HelpEntry *e;
    WCHAR line[256];

    e = HelpEntries(&count);
    lang = Lang_Get();
    w = a->tui.cols - 6;
    if (w > 92) w = 92;
    if (w < 40) w = 40;
    h = a->tui.rows - 4;
    if (h > 28) h = 28;
    if (h < 12) h = 12;
    x = (a->tui.cols - w) / 2;
    y = (a->tui.rows - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    colW = (w - 4) / 2;
    leftX = x + 2;
    rightX = x + 2 + colW + 2;
    y0 = y + 2;
    perPage = h - 4;                       /* 上下边框 + 标题 + 提示各占一行 */
    if (perPage < 1) perPage = 1;
    n = (count + 1) / 2;                   /* 左列条目数 */
    maxTop = n - perPage;
    if (maxTop < 0) maxTop = 0;

    for (;;)
    {
        TuiBegin(&a->tui);
        TuiBox(&a->tui, x, y, w, h, ATTR_BORDER);
        TuiPrintAt(&a->tui, x + 2, y + 1, ATTR_TITLE, UI(HELP_TITLE));
        for (i = 0; i < perPage; i++)
        {
            int li = top + i, ri = li + n;
            if (li < n)
            {
                WcsCpy(line, lang == 1 ? e[li].keyEn : e[li].keyZh);
                WcsCat(line, L"  ");
                WcsCat(line, lang == 1 ? e[li].descEn : e[li].descZh);
                TruncCpy(line, line, colW - 2);
                TuiPrintAt(&a->tui, leftX, y0 + i, ATTR_INFO, line);
            }
            if (ri < count)
            {
                WcsCpy(line, lang == 1 ? e[ri].keyEn : e[ri].keyZh);
                WcsCat(line, L"  ");
                WcsCat(line, lang == 1 ? e[ri].descEn : e[ri].descZh);
                TruncCpy(line, line, w - (rightX - x) - 2);
                TuiPrintAt(&a->tui, rightX, y0 + i, ATTR_INFO, line);
            }
        }
        TuiPrintAt(&a->tui, x + 2, y + h - 2, ATTR_DIM, UI(HELP_HINT));
        TuiEnd(&a->tui);
        TuiWait(&a->tui, &key, &mx, &my);

        if (key == 27 || key == 'q' || key == 'Q' || key == 'h' || key == 'H')
            break;
        if (key == KEY_UP || key == KEY_WHEEL_UP)
        {
            if (top > 0) top--;
        }
        else if (key == KEY_DOWN || key == KEY_WHEEL_DOWN)
        {
            if (top < maxTop) top++;
        }
        else if (key == KEY_PGUP || key == KEY_INFO_PGUP)
        {
            top -= perPage;
            if (top < 0) top = 0;
        }
        else if (key == KEY_PGDN || key == KEY_INFO_PGDN)
        {
            top += perPage;
            if (top > maxTop) top = maxTop;
        }
        else if (key == KEY_HOME || key == KEY_INFO_HOME)
            top = 0;
        else if (key == KEY_END || key == KEY_INFO_END)
            top = maxTop;
    }
    TuiInvalidate(&a->tui);
}

/* 按播放次数降序排列统计条目；三路划分避免大量相同次数时退化 */
static void StatsSortRange(PlayStat *s, int *ord, int lo, int hi)
{
    int pivot, i, lt, gt, t;
    if (hi <= lo) return;
    pivot = s[ord[lo + (hi - lo) / 2]].count;
    lt = lo; i = lo; gt = hi;
    while (i <= gt)
    {
        int c = s[ord[i]].count;
        if (c > pivot)
        {
            t = ord[lt]; ord[lt] = ord[i]; ord[i] = t;
            lt++; i++;
        }
        else if (c < pivot)
        {
            t = ord[i]; ord[i] = ord[gt]; ord[gt] = t;
            gt--;
        }
        else i++;
    }
    StatsSortRange(s, ord, lo, lt - 1);
    StatsSortRange(s, ord, gt + 1, hi);
}

/* 播放统计榜：按播放次数降序，支持上下键/滚轮/翻页浏览 */
void ShowStats(App *a)
{
    int *ord = NULL, count = a->statsCount, key, mx, my, top = 0, maxTop, perPage;
    int w, h, x, y, i, total = 0;
    WCHAR line[MAX_PATH + 64], num[32];

    if (count > 0)
    {
        ord = (int *)MemAlloc(count * (int)sizeof(int));
        if (ord == NULL) return;
        for (i = 0; i < count; i++)
        {
            ord[i] = i;
            total += a->stats[i].count;
        }
        StatsSortRange(a->stats, ord, 0, count - 1);
    }
    w = a->tui.cols - 6;
    if (w > 100) w = 100;
    if (w < 40) w = 40;
    h = a->tui.rows - 4;
    if (h > 26) h = 26;
    if (h < 10) h = 10;
    x = (a->tui.cols - w) / 2;
    y = (a->tui.rows - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    perPage = h - 4;
    maxTop = count - perPage;
    if (maxTop < 0) maxTop = 0;

    for (;;)
    {
        TuiBegin(&a->tui);
        TuiBox(&a->tui, x, y, w, h, ATTR_BORDER);
        WcsCpy(line, UI(STATS_TITLE));
        WcsCat(line, L"[");
        IntToW(total, line + WcsLen(line));
        WcsCat(line, L"]");
        TuiPrintAt(&a->tui, x + 2, y + 1, ATTR_TITLE, line);
        if (count == 0)
            TuiPrintAt(&a->tui, x + 2, y + 2, ATTR_DIM, UI(STATS_EMPTY));
        for (i = 0; i < perPage && top + i < count; i++)
        {
            PlayStat *s = &a->stats[ord[top + i]];
            IntToW(s->count, num);
            WcsCpy(line, num);
            while (DispWidth(line) < 5) WcsCatCh(line, L' ');
            WcsCat(line, L" ");
            WcsCat(line, s->path);
            WcsCat(line, L"  ");
            WcsCat(line, s->last);
            TruncCpy(line, line, w - 4);
            TuiPrintAt(&a->tui, x + 2, y + 2 + i, ATTR_INFO, line);
        }
        TuiPrintAt(&a->tui, x + 2, y + h - 2, ATTR_DIM, UI(STATS_HINT));
        TuiEnd(&a->tui);
        TuiWait(&a->tui, &key, &mx, &my);

        if (key == 27 || key == 'q' || key == 'Q' || key == 'k' || key == 'K')
            break;
        if (key == KEY_UP || key == KEY_WHEEL_UP)
        {
            if (top > 0) top--;
        }
        else if (key == KEY_DOWN || key == KEY_WHEEL_DOWN)
        {
            if (top < maxTop) top++;
        }
        else if (key == KEY_PGUP || key == KEY_INFO_PGUP)
        {
            top -= perPage;
            if (top < 0) top = 0;
        }
        else if (key == KEY_PGDN || key == KEY_INFO_PGDN)
        {
            top += perPage;
            if (top > maxTop) top = maxTop;
        }
        else if (key == KEY_HOME || key == KEY_INFO_HOME)
            top = 0;
        else if (key == KEY_END || key == KEY_INFO_END)
            top = maxTop;
    }
    if (ord != NULL) MemFree(ord);
    TuiInvalidate(&a->tui);
}

/* 关于对话框：自绘 TUI 弹窗，显示版本、简介与可点击的主页链接。 */
void ShowAbout(App *a)
{
    WCHAR line1[96], link[128];
    int key, mx, my;
    int w = 52, h = 10;
    int x, y, linkY, linkX, linkLen;

    WcsCpy(line1, L"ConPlayer " APP_VERSION_W);
    WcsCpy(link, APP_HOMEPAGE);
    if (w > a->tui.cols - 2) w = a->tui.cols - 2;
    if (h > a->tui.rows - 2) h = a->tui.rows - 2;
    if (w < 30) w = 30;
    if (h < 10) h = 10;
    x = (a->tui.cols - w) / 2;
    y = (a->tui.rows - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    linkX = x + 2 + DispWidth(UI(ABOUT_HOME));  /* 链接起点随语言前缀宽度变化 */
    linkY = y + 5;
    /* 窄窗口下截断链接，保证点击热区与实际显示一致 */
    {
        WCHAR clipped[128];

        TruncCpy(clipped, link, w - (linkX - x) - 2);
        WcsCpy(link, clipped);
    }
    linkLen = DispWidth(link);

    for (;;)
    {
        TuiBegin(&a->tui);
        TuiBox(&a->tui, x, y, w, h, ATTR_BORDER);
        TuiPrintAt(&a->tui, x + 2, y + 1, ATTR_TITLE, UI(ABOUT_TITLE));
        TuiPrintAt(&a->tui, x + 2, y + 3, ATTR_LYRIC, line1);
        TuiPrintAt(&a->tui, x + 2, y + 4, ATTR_INFO, UI(ABOUT_DESC));
        TuiPrintAt(&a->tui, x + 2, linkY, ATTR_INFO, UI(ABOUT_HOME));
        TuiPrintAt(&a->tui, linkX, linkY, ATTR_LYRIC_NEAR, link);  /* 高亮=可点击 */
        TuiPrintAt(&a->tui, x + 2, y + h - 2, ATTR_DIM,
                   UI(ABOUT_HINT));
        TuiEnd(&a->tui);
        TuiWait(&a->tui, &key, &mx, &my);
        if (key == 'o' || key == 'O' || key == 13)
        {

            OpenHomepage();
            SetMsg(a, UI(HOME_OPENED));
            break;
        }
        if (key == KEY_MOUSE &&
            my == linkY && mx >= linkX && mx < linkX + linkLen)
        {

            OpenHomepage();
            SetMsg(a, UI(HOME_OPENED));
            break;
        }
        break;                           /* 其它任意键返回 */
    }
}

/* 调试模式收尾：打印提示并等一次按键，避免外部终端窗口一闪而过。
   此时 AppMain 已 TuiDone 恢复控制台原模式，直接读原始输入记录即可。 */
void DebugPause(void)
{
    const WCHAR *bye = UI(DEBUG_EXIT);
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE hIn = GetStdHandle(STD_INPUT_HANDLE);
    DWORD written = 0;
    INPUT_RECORD ir;
    DWORD num;

    WriteConsoleW(hOut, bye, (DWORD)WcsLen(bye), &written, NULL);
    for (;;)
    {
        if (ReadConsoleInputW(hIn, &ir, 1, &num) && num > 0 &&
            ir.EventType == KEY_EVENT && ir.Event.KeyEvent.bKeyDown)
            break;
    }
}


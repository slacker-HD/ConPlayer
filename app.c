/* ConPlayer - 主循环、按键处理与配置。 */
#include "app.h"
#include "version.h"
#include "lang.h"

#define WHEEL_LINES 3               /* 鼠标滚轮每格滚动列表的行数 */
#define INFO_PAGE_LINES 8           /* 信息页简介翻页行数 */

static int ImportM3u(App *a, const WCHAR *path, int quiet, int replace);

int IsNavKey(int k)
{
    return k == KEY_UP || k == KEY_DOWN || k == KEY_LEFT || k == KEY_RIGHT ||
           k == KEY_PGUP || k == KEY_PGDN || k == KEY_HOME || k == KEY_END ||
           k == KEY_DELETE || k == KEY_MOUSE || k == KEY_MOUSE_DBL ||
           k == KEY_MOUSE_DRAG || k == KEY_MOUSE_UP ||
           k == KEY_WHEEL_UP || k == KEY_WHEEL_DOWN || k == KEY_SHIFT_O;
}

void SetMsg(App *a, const WCHAR *s)
{
    WcsCpy(a->msg, s);
    a->msgTick = GetTickCount() + 4000;
}

/* 信息页简介滚动：滚轮与 Shift+翻页键共用，负数上滚、正数下滚。
   上界交给渲染时 clamp，这里只兜住下界。 */
static void ScrollBio(App *a, int delta)
{
    a->wikiScroll += delta;
    if (a->wikiScroll < 0) a->wikiScroll = 0;
}

/* 切歌后同步信息页：歌词视图不联网，减少资源占用；成功或查询中复用结果，
   失败时允许重试（网络偶发失败不应永久留在「未找到」）。
   返回 0=无歌手/无需查询，1=复用已有结果，2=已发起新查询。 */
int WikiRefresh(App *a)
{
    const WCHAR *artist;
    if (!a->infoView) return 0;
    artist = a->meta.artist[0] ? a->meta.artist : NULL;
    if (artist == NULL)
    {
        /* 无歌手标签时清掉上一首的百科结果，避免信息页残留旧歌手资料 */
        Wiki_Cancel(&a->wiki);
        a->wikiArtist[0] = 0;
        return 0;
    }
    a->wikiScroll = 0;
    if (WcsCmpI(artist, a->wikiArtist) == 0 &&
        (a->wiki.state == WIKI_READY || a->wiki.state == WIKI_LOADING))
        return 1;
    /* 仅换歌手时重置自动重试次数；同歌手失败重试不能再清零，否则会无限重查 */
    if (WcsCmpI(artist, a->wikiArtist) != 0) a->wikiRetry = 0;
    WcsCpy(a->wikiArtist, artist);
    Wiki_Query(&a->wiki, artist);
    return 2;
}

/* 按显示列宽截断：中文算 2 列，英文算 1 列。
   这里只决定「最多放几个字符」，实际绘制由双缓冲差异提交完成。 */
void TruncCpy(WCHAR *dst, const WCHAR *src, int max)
{
    int i = 0, used = 0;
    if (max <= 0) { dst[0] = 0; return; }
    while (src[i] != 0)
    {
        int w = TuiCharWidth(src[i]);
        if (used + w > max) break;
        dst[i] = src[i];
        used += w;
        i++;
    }
    dst[i] = 0;
}

/* 状态栏统一输出：去掉内容自带的行首空格，强制一格缩进，
   保证消息行/搜索行/键位行的第一列始终对齐（avail = innerW - 3）。 */
void BarLine(TUI *t, int x, int y, int avail, WORD attr, const WCHAR *s)
{
    WCHAR buf[MAX_PATH];
    const WCHAR *p = s;
    while (*p == L' ') p++;                 /* 统一剥掉原有前导空格 */
    buf[0] = L' ';                          /* 所有状态行固定一格缩进 */
    TruncCpy(buf + 1, p, avail);
    TuiPrintAt(t, x, y, attr, buf);
}

/* 按显示列宽计算字符串长度：中文/全角算 2 列。
   不能用 WcsLen 推进绘制光标，否则中文会被少数列、后续字符压字。 */
int DispWidth(const WCHAR *s)
{
    int w = 0;
    while (*s != 0)
    {
        w += TuiCharWidth(*s);
        s++;
    }
    return w;
}

/* 画一个状态标签块 "[文本]"，剩余宽度不足则整块跳过，返回新的绘制列。
   标签间留 1 列间隔；光标按显示列宽推进，中文不会被压字。 */
int DrawTag(TUI *t, int col, int y, int innerW, const WCHAR *text)
{
    int w = DispWidth(text);
    if (col + w > innerW) return col;
    TuiPrintAt(t, col, y, ATTR_INFOTAG, text);
    return col + w + 1;
}

/* 歌词偏移显示：带一位小数（0.5s 步长），避免整数除法把 500ms 显示成 0s */
void FormatOffset(int ms, WCHAR *out)
{
    int neg = ms < 0;
    int v = neg ? -ms : ms;
    WCHAR num[16];
    out[0] = 0;
    if (neg) WcsCatCh(out, L'-');
    IntToW(v / 1000, num);
    WcsCat(out, num);
    WcsCatCh(out, L'.');
    IntToW((v % 1000) / 100, num);
    WcsCat(out, num);
}

void FormatTime(int ms, WCHAR *out)
{
    int sec, h, m, s;
    WCHAR num[16];
    if (ms < 0) ms = 0;
    sec = ms / 1000;
    h = sec / 3600;
    m = (sec / 60) % 60;
    s = sec % 60;
    IntToW(h, out);
    WcsCatCh(out, L':');
    IntToW2(m, num);
    WcsCat(out, num);
    WcsCatCh(out, L':');
    IntToW2(s, num);
    WcsCat(out, num);
}

/* 顶栏右侧时钟：完整=版本 · 日期 周几 时:分，精简=只 时:分 */
void FormatClock(WCHAR *out, int full)
{
    static const WCHAR *wdZh[] = { L"日", L"一", L"二", L"三", L"四", L"五", L"六" };
    static const WCHAR *wdEn[] = { L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat" };
    SYSTEMTIME st;
    WCHAR num[8];
    GetLocalTime(&st);
    out[0] = 0;
    if (full)
    {
        WcsCpy(out, L"v" APP_VERSION_W L" \x00B7 ");
        IntToW(st.wYear, num); WcsCat(out, num); WcsCatCh(out, L'-');
        IntToW2(st.wMonth, num); WcsCat(out, num); WcsCatCh(out, L'-');
        IntToW2(st.wDay, num); WcsCat(out, num);
        WcsCatCh(out, L' ');
        if (Lang_Get() == 1)
            WcsCat(out, wdEn[st.wDayOfWeek]);
        else
        {
            WcsCatCh(out, L'周');
            WcsCat(out, wdZh[st.wDayOfWeek]);
        }
        WcsCatCh(out, L' ');
    }
    IntToW2(st.wHour, num); WcsCat(out, num); WcsCatCh(out, L':');
    IntToW2(st.wMinute, num); WcsCat(out, num);
}

static void Update(App *a)
{
    DWORD now = GetTickCount();
    FadeUpdate(a, now);                 /* 每帧推进，不受 200ms 节流影响 */
    if (a->sleepUntil != 0 && now >= a->sleepUntil)
    {
        a->sleepUntil = 0;
        FadeReset(a);                   /* 睡眠到点：取消待切歌 */
        PlayerStop(&a->player);
        SetMsg(a, UI(SLEEP_TIMEOUT));
    }
    if (now - a->lastTick < 200) return;
    a->lastTick = now;
    if (!a->player.open || !a->player.started) return;
    if (now - a->playTick < 1000) return;
    if (PlayerMode(&a->player) == PLAYER_STOPPED) AutoNext(a);
}

/* ---------- 配置读写：委托 config.c，app.c 只做 App <-> Config 映射 ---------- */
static void LoadConfig(App *a)
{
    Config cfg;
    Config_Init(&cfg);          /* 配置缺失/损坏时保留默认值 */
    Config_Load(&cfg);
    a->mode = cfg.mode;
    a->player.volume = cfg.volume;
    a->splitPct = cfg.splitPct;
    a->autoResume = cfg.autoResume;
    a->fade = cfg.fade;
    a->infoView = cfg.infoView;
    Lang_Set(cfg.lang);
    WcsCpy(a->listPath, cfg.musicDir);
    WcsCpy(a->lrcDir, cfg.lrcDir);
    WcsCpy(a->m3uFile, cfg.m3uFile);
    a->m3uMode = cfg.m3uMode;
}

void SaveConfig(App *a)
{
    Config cfg;
    cfg.mode = a->mode;
    cfg.volume = a->player.volume;
    cfg.splitPct = a->splitPct;
    cfg.autoResume = a->autoResume;
    cfg.fade = a->fade;
    cfg.lang = Lang_Get();
    cfg.infoView = a->infoView;
    WcsCpy(cfg.musicDir, a->listPath);
    WcsCpy(cfg.lrcDir, a->lrcDir);
    WcsCpy(cfg.m3uFile, a->m3uFile);
    cfg.m3uMode = a->m3uMode;
    Config_Save(&cfg);
}

static void ScanInto(App *a, const WCHAR *dir, const WCHAR *prefix)
{
    WCHAR msg[160];
    int n;
    /* 单一事实来源：每次都从空列表重建，杜绝重复累加/残留。 */
    PlaylistDone(&a->pl);
    PlaylistInit(&a->pl);
    n = PlaylistScanDir(&a->pl, dir);
    WcsCpy(a->listPath, dir);     /* 记住音乐目录，写入 cfg */
    PlaylistSort(&a->pl);
    WcsCpy(msg, prefix);
    IntToW(n, msg + WcsLen(msg));
    WcsCat(msg, UI(TRACKS));
    SetMsg(a, msg);
    ClearSearch(a);                 /* 换目录后旧关键词失效 */
    FadeReset(a);                   /* 待播索引失效，取消淡入淡出 */
    ZeroMem(&a->meta, sizeof(TrackMeta));
    HistClear(a);                   /* 旧索引失效，播放历史一并清空 */
    ShuffleClear(a);                /* 洗牌序随列表一起重建 */
    QueueClear(a);                  /* 旧索引失效，临时队列一并清空 */
    a->sleepUntil = 0;              /* 换列表取消睡眠定时 */
    a->sel = 0;
    a->listTop = 0;
}

static void InitPlaylist(App *a, const WCHAR *startDir)
{
    /* 替换模式：只加载上次导入的 M3U，不扫描音乐目录；文件失效则回退到目录扫描 */
    if (a->m3uMode == 1 && a->m3uFile[0] != 0 &&
        GetFileAttributesW(a->m3uFile) != INVALID_FILE_ATTRIBUTES)
    {
        PlaylistDone(&a->pl);
        PlaylistInit(&a->pl);
        ClearSearch(a);
        FadeReset(a);
        ZeroMem(&a->meta, sizeof(TrackMeta));
        HistClear(a);
        ShuffleClear(a);
        QueueClear(a);
        a->sleepUntil = 0;
        a->sel = 0;
        a->listTop = 0;
        if (ImportM3u(a, a->m3uFile, 1, 1) > 0) return;
    }
    /* 目录是列表的基础来源。命令行目录优先级最高，其次是配置里的目录；
       没有目录就保持空列表（界面提示按 G），不扫描 EXE 目录。 */
    if (startDir != NULL && startDir[0] != 0 && DirExists(startDir))
        ScanInto(a, startDir, UI(SCANNED));
    else if (a->listPath[0] != 0 && DirExists(a->listPath))
        ScanInto(a, a->listPath, UI(RESCANNED));
    else
    {
        a->listPath[0] = 0;
        ClearSearch(a);
        SetMsg(a, UI(ADD_DIR_HINT));
    }
    if (a->m3uFile[0] != 0)
        ImportM3u(a, a->m3uFile, 1, 0); /* 追加模式：追加上次导入的 M3U 歌单 */
}

static void AddFolder(App *a)
{
    WCHAR dir[MAX_PATH];
    if (!Prompt(a, UI(ADD_DIR_PROMPT), dir, MAX_PATH)) return;
    if (!DirExists(dir))
    {
        SetMsg(a, UI(DIR_NOT_EXIST));
        return;
    }
    a->m3uFile[0] = 0;                 /* 换目录即重建列表，清掉旧导入记录 */
    a->m3uMode = 0;
    ScanInto(a, dir, UI(ADDED));
    SaveConfig(a);
}

static void ClearList(App *a)
{
    PlayerStop(&a->player);
    PlaylistDone(&a->pl);
    PlaylistInit(&a->pl);
    a->listPath[0] = 0;   /* 单一事实来源：清空列表同时清掉记忆的目录与导入列表 */
    a->m3uFile[0] = 0;
    a->m3uMode = 0;
    ClearSearch(a);
    FadeReset(a);
    ZeroMem(&a->meta, sizeof(TrackMeta));
    HistClear(a);
    ShuffleClear(a);
    QueueClear(a);
    a->sleepUntil = 0;
    a->sel = 0;
    a->listTop = 0;
    SaveConfig(a);
    SetMsg(a, UI(LIST_CLEARED));
}

/* 导出当前列表（或过滤结果）为 UTF-8 BOM 的 M3U 歌单：
   由用户指定目录和文件名，未写扩展名时自动补 .m3u8；曲目写绝对路径。 */
static void ExportM3u(App *a)
{
    WCHAR path[MAX_PATH], full[MAX_PATH], line[MAX_PATH];
    char utf8[MAX_PATH * 4];
    HANDLE h;
    DWORD written;
    int i, idx, n, len, slash, dot, count = 0;
    static const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
    static const char head[] = "#EXTM3U\r\n";

    if (ViewCount(a) <= 0)
    {
        SetMsg(a, UI(EXPORT_EMPTY));
        return;
    }
    if (!Prompt(a, UI(EXPORT_PROMPT), path, MAX_PATH)) return;
    WcsTrim(path);
    if (path[0] == 0) return;

    /* 只看文件名部分是否带扩展名，避免目录名中的点被误判 */
    len = WcsLen(path);
    slash = -1;
    for (i = 0; i < len; i++) if (path[i] == L'\\') slash = i;
    dot = -1;
    for (i = slash + 1; i < len; i++) if (path[i] == L'.') dot = i;
    if (dot < 0) WcsCat(path, L".m3u8");

    if (path[1] != L':' && !(path[0] == L'\\' && path[1] == L'\\'))
    {
        if (GetFullPathNameW(path, MAX_PATH, full, NULL) == 0) return;
        WcsCpy(path, full);
    }
    h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        SetMsg(a, UI(EXPORT_FAIL));
        return;
    }

    WriteFile(h, bom, 3, &written, NULL);
    WriteFile(h, head, (DWORD)(sizeof(head) - 1), &written, NULL);
    for (i = 0; i < ViewCount(a); i++)
    {
        idx = ViewReal(a, i);
        if (idx < 0 || idx >= a->pl.count) continue;
        n = WideToMulti(CP_UTF8, a->pl.items[idx], utf8, (int)sizeof(utf8));
        if (n <= 1) continue;
        WriteFile(h, utf8, (DWORD)(n - 1), &written, NULL);   /* 去掉结尾 0 */
        WriteFile(h, "\r\n", 2, &written, NULL);
        count++;
    }
    CloseHandle(h);
    WcsCpy(line, UI(EXPORTED));
    IntToW(count, line + WcsLen(line));
    WcsCat(line, UI(EXPORT_SUFFIX));
    SetMsg(a, line);
}

/* 导入 M3U 歌单（.m3u / .m3u8）：跳过 #EXTINF 等注释与网络 URL，相对路径按 m3u 所在目录解析，
   找不到时再试音乐根目录；兼容 UTF-8(BOM/无 BOM) 与 GBK。
   replace=1 替换为歌单内容（保留 M3U 顺序）；replace=0 追加到当前列表并去重排序。 */
static int ImportM3u(App *a, const WCHAR *path, int quiet, int replace)
{
    void *raw = NULL;
    int rawLen = 0, count = 0, cp = CP_ACP, i;
    unsigned char *b;
    WCHAR *text, *p, m3uDir[MAX_PATH], full[MAX_PATH], line[MAX_PATH];
    DWORD attr;
    Playlist tmp;

    if (path == NULL || path[0] == 0) return 0;
    if (!ReadWholeFile(path, &raw, &rawLen) || raw == NULL)
    {
        if (!quiet) SetMsg(a, UI(IMPORT_FAIL));
        return 0;
    }
    b = (unsigned char *)raw;
    if (rawLen >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF)
    {
        cp = CP_UTF8;
        b += 3;
        rawLen -= 3;
    }
    else if (rawLen > 0 &&
             MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                 (const char *)b, rawLen, NULL, 0) > 0)
        cp = CP_UTF8;

    text = (WCHAR *)MemAlloc((rawLen + 1) * (int)sizeof(WCHAR));
    if (text == NULL) { MemFree(raw); return 0; }
    if (MultiByteToWideChar(cp, 0, (const char *)b, rawLen,
                            text, rawLen + 1) <= 0)
        text[0] = 0;

    PlaylistInit(&tmp);
    PathDir(path, m3uDir, MAX_PATH);
    for (p = text; *p != 0; )
    {
        int n = 0, k = 0;
        while (p[n] != 0 && p[n] != L'\r' && p[n] != L'\n') n++;
        while (k < n && k < MAX_PATH - 1) { line[k] = p[k]; k++; }
        line[k] = 0;
        p += n;
        while (*p == L'\r' || *p == L'\n') p++;
        WcsTrim(line);
        if (line[0] == 0 || line[0] == L'#' || WcsContainI(line, L"://")) continue;

        if (line[1] == L':' || (line[0] == L'\\' && line[1] == L'\\'))
            WcsCpy(full, line);
        else
        {
            PathJoin(full, MAX_PATH, m3uDir, line);
            attr = GetFileAttributesW(full);
            if ((attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) &&
                a->listPath[0] != 0)
                PathJoin(full, MAX_PATH, a->listPath, line);
        }
        attr = GetFileAttributesW(full);
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY) != 0)
            continue;
        if (PlaylistAddUnique(&tmp, full)) count++;
    }
    MemFree(text);
    MemFree(raw);

    if (count > 0)
    {
        WCHAR msg[160];
        int added = count;
        if (replace)
        {
            /* 解析出有效曲目后才替换，坏文件不会清空现有列表；保留 M3U 顺序 */
            PlaylistDone(&a->pl);
            a->pl = tmp;
            ClearSearch(a);
            FadeReset(a);
            ZeroMem(&a->meta, sizeof(TrackMeta));
            HistClear(a);
            ShuffleClear(a);
            QueueClear(a);
            a->sleepUntil = 0;
            a->sel = 0;
            a->listTop = 0;
        }
        else
        {
            added = 0;
            for (i = 0; i < tmp.count; i++)
                added += PlaylistAddUnique(&a->pl, tmp.items[i]);
            PlaylistDone(&tmp);
            PlaylistSort(&a->pl);
            HistClear(a);               /* 索引变化，旧历史/洗牌/队列失效 */
            ShuffleClear(a);
            QueueClear(a);
            FadeReset(a);
        }
        RebuildView(a);
        if (!quiet)
        {
            WcsCpy(msg, UI(IMPORT_PREFIX));
            IntToW(added, msg + WcsLen(msg));
            WcsCat(msg, UI(IMPORT_SUFFIX));
            SetMsg(a, msg);
        }
        return added;
    }
    PlaylistDone(&tmp);
    if (!quiet) SetMsg(a, UI(IMPORT_NONE));
    return 0;
}

static void ImportPlaylist(App *a, int replace)
{
    WCHAR path[MAX_PATH], full[MAX_PATH];
    if (!Prompt(a, UI(IMPORT_PROMPT), path, MAX_PATH)) return;
    if (path[0] == 0) return;
    if (path[1] != L':' && !(path[0] == L'\\' && path[1] == L'\\'))
    {
        if (GetFullPathNameW(path, MAX_PATH, full, NULL) == 0) return;
        WcsCpy(path, full);
    }
    if (ImportM3u(a, path, 0, replace) > 0)
    {
        WcsCpy(a->m3uFile, path);
        a->m3uMode = replace ? 1 : 0;
        SaveConfig(a);
    }
}

/* 信息行标签动作：键盘快捷键与鼠标点击共用，避免两处逻辑漂移 */
static void TagTogglePlay(App *a)
{
    if (a->player.open && PlayerMode(&a->player) == PLAYER_PLAYING)
        FadeReset(a);               /* 暂停时停止动画并恢复音量 */
    PlayerToggle(&a->player);
    a->playTick = GetTickCount();
}

static void TagToggleMute(App *a)
{
    FadeAbort(a);
    PlayerMuteToggle(&a->player);
}

static void TagCycleMode(App *a)
{
    a->mode = (a->mode + 1) % 5;
    SaveConfig(a);
}

static void TagToggleAuto(App *a)
{
    a->autoResume = !a->autoResume;
    SaveConfig(a);
    SetMsg(a, a->autoResume ? UI(AUTOPLAY_ON) : UI(AUTOPLAY_OFF));
}

static void TagToggleSleep(App *a)
{
    if (a->sleepUntil != 0)
    {
        a->sleepUntil = 0;
        SetMsg(a, UI(SLEEP_CANCELLED));
        return;
    }
    {
        WCHAR minStr[32];
        int minutes;
        if (!Prompt(a, UI(SLEEP_PROMPT), minStr, 32)) return;
        minutes = AtoiW(minStr);
        if (minutes < 1 || minutes > 600)
        {
            SetMsg(a, UI(SLEEP_RANGE));
            return;
        }
        a->sleepUntil = GetTickCount() + (DWORD)minutes * 60000u;
        WcsCpy(minStr, UI(SLEEP_SET));
        IntToW(minutes, minStr + WcsLen(minStr));
        WcsCat(minStr, UI(SLEEP_MIN));
        SetMsg(a, minStr);
    }
}

static void TagCycleView(App *a)
{
    if (a->viewMode == VIEW_ALL)
    {
        SetViewMode(a, VIEW_FAV);
        SetMsg(a, UI(VIEW_ONLY_FAV));
    }
    else if (a->viewMode == VIEW_FAV)
    {
        SetViewMode(a, VIEW_RECENT);
        SetMsg(a, UI(VIEW_RECENT));
    }
    else
    {
        SetViewMode(a, VIEW_ALL);
        SetMsg(a, UI(VIEW_ALL));
    }
}

static void TagVolume(App *a, int delta)
{
    FadeAbort(a);
    PlayerSetVolume(&a->player, a->player.volume + delta);
}

/* 命中信息行标签：仅 y=3 且落在标签文字矩形内才响应 */
static int InfoTagHit(App *a, int mx, int my)
{
    int i;
    if (my != 3) return -1;
    for (i = 0; i < ITAG_COUNT; i++)
    {
        InfoTag *g = &a->infoTags[i];
        if (g->w > 0 && mx >= g->x && mx < g->x + g->w) return i;
    }
    return -1;
}

static void HandleKey(App *a, int key, int mx, int my)
{
    int visible, idx, vpos, n;

    /* 搜索输入模式：字符实时过滤，Enter 确认，Esc 清除，退格删字 */
    if (a->searching)
    {
        if (key == 27)
        {
            ClearSearch(a);
            SetMsg(a, UI(SEARCH_CLEARED));
            return;
        }
        if (key == 13)
        {
            a->searching = 0;
            SetMsg(a, UI(SEARCH_APPLIED));
            return;
        }
        if (key == 8)
        {
            n = WcsLen(a->search);
            if (n > 0) a->search[n - 1] = 0;

            RebuildView(a);
            return;
        }
        /* 排除 TUI 自定义键码 1001..1101；中文码元远大于此，可正常输入 */
        if (key >= 32 && (key < KEY_UP || key > 1101))
        {
            n = WcsLen(a->search);
            if (n < 127)
            {
                a->search[n] = (WCHAR)key;
                a->search[n + 1] = 0;

                RebuildView(a);
            }
            return;
        }
        return;                          /* 输入时忽略方向键等功能键 */
    }

    switch (key)
    {
    case 'q':
    case 'Q':
        a->quit = 1;
        break;
    case ',':
        SkipByMode(a, 0);
        break;
    case '.':
        SkipByMode(a, 1);
        break;
    case '[':                       /* 分隔线左移：缩小列表、扩大歌词 */
        a->splitPct -= 2;
        if (a->splitPct < 10) a->splitPct = 10;
        TuiInvalidate(&a->tui);     /* 宽字符随列宽重排，强制全帧对齐 */
        SaveConfig(a);
        break;
    case ']':                       /* 分隔线右移：扩大列表、缩小歌词 */
        a->splitPct += 2;
        if (a->splitPct > 90) a->splitPct = 90;
        TuiInvalidate(&a->tui);
        SaveConfig(a);
        break;
    case 'p':
    case 'P':
    case ' ':
        TagTogglePlay(a);
        break;
    case '+':
    case '=':
        TagVolume(a, 10);
        break;
    case '-':
    case '_':
        TagVolume(a, -10);
        break;
    case 's':
    case 'S':
        FadeReset(a);
        PlayerStop(&a->player);
        break;
    case 't':
    case 'T':                       /* 睡眠模式：输入分钟数，0/再次按取消 */
        TagToggleSleep(a);
        break;
    case 'e':
    case 'E':
        ExportM3u(a);
        break;
    case 'o':
    case 'O':
        ImportPlaylist(a, 1);       /* 替换播放列表为 M3U 歌单 */
        break;
    case KEY_SHIFT_O:
        ImportPlaylist(a, 0);       /* Shift+O：追加到当前列表 */
        break;
    case 'y':
    case 'Y':                       /* 只控制启动后是否自动播放，曲目始终恢复 */
        TagToggleAuto(a);
        break;
    case 'b':
    case 'B':                       /* 切歌淡出淡入开关 */
        FadeToggle(a);
        break;
    case 'm':
    case 'M':
        TagToggleMute(a);
        break;
    case 'd':
    case 'D':
        TagCycleMode(a);
        break;
    case 'c':
    case 'C':
        ClearList(a);
        break;
    case 'i':
    case 'I':                       /* 中/英界面语言切换 */
        Lang_Set(1 - Lang_Get());
        SaveConfig(a);
        TuiInvalidate(&a->tui);
        SetMsg(a, Lang_Get() == 1 ? L"English" : L"\u4e2d\u6587");
        break;
    case 'a':
    case 'A':
        ShowAbout(a);
        break;
    case 'h':
    case 'H':                       /* 快捷键帮助 */
        ShowHelp(a);
        break;
    case 'k':
    case 'K':                       /* 播放统计榜 */
        ShowStats(a);
        break;
    case 'r':
    case 'R':
    {
        WCHAR dir[MAX_PATH];
        if (Prompt(a, UI(LRCDIR_PROMPT), dir, MAX_PATH))
        {
            if (!DirExists(dir))
            {
                SetMsg(a, UI(DIR_NOT_EXIST));
                break;
            }
            WcsCpy(a->lrcDir, dir);
            if (a->lrcDir[WcsLen(a->lrcDir) - 1] != L'\\')
                WcsCatCh(a->lrcDir, L'\\');
            SaveConfig(a);
            SetMsg(a, UI(LRCDIR_SAVED));
        }
        break;
    }
    case 'l':
    case 'L':
    {
        WCHAR track[MAX_PATH];
        int st = LyricsDl_Poll(&a->lyricsDl);
        if (st == LRC_DL_RUNNING)
        {
            SetMsg(a, UI(LRC_SEARCHING));
            break;
        }
        if (st == LRC_DL_READY)
        {
            /* 主循环已自动弹预览；这里兜底防止漏掉 */
            if (ShowLyricPreview(a))
            {
                if (LyricsDl_Save(&a->lyricsDl))
                    TryLoadLrc(a, a->lyricsDl.track);
            }
            else
                LyricsDl_Cancel(&a->lyricsDl);
            break;
        }
        CurrentTrack(a, track);
        if (track[0] == 0)
        {
            SetMsg(a, UI(LRC_NO_TRACK));
            break;
        }
        if (!LyricsDl_Fetch(&a->lyricsDl, track, a->lrcDir))
            SetMsg(a, UI(LRC_CANT_START));
        else
            SetMsg(a, UI(LRC_SEARCH_WAIT));
        break;
    }
    case 'u':
    case 'U':                       /* 加入/移出下一首临时队列 */
        if (a->sel >= 0 && a->sel < a->pl.count)
            QueueToggle(a, a->sel);
        else
            SetMsg(a, UI(SELECT_TRACK));
        break;
    case 'f':
    case 'F':                       /* 收藏/取消当前曲目 */
        if (a->sel >= 0 && a->sel < a->pl.count)
            FavToggle(a, a->pl.items[a->sel]);
        else
            SetMsg(a, UI(SELECT_TRACK));
        break;
    case 'v':
    case 'V':                       /* 只看收藏 / 回到全部 */
        if (a->viewMode == VIEW_FAV)
        {
            SetViewMode(a, VIEW_ALL);
            SetMsg(a, UI(VIEW_ALL));
        }
        else
        {
            SetViewMode(a, VIEW_FAV);
            SetMsg(a, UI(VIEW_ONLY_FAV));
        }
        break;
    case 'n':
    case 'N':                       /* 最近播放 / 回到全部 */
        if (a->viewMode == VIEW_RECENT)
        {
            SetViewMode(a, VIEW_ALL);
            SetMsg(a, UI(VIEW_ALL));
        }
        else
        {
            SetViewMode(a, VIEW_RECENT);
            SetMsg(a, UI(VIEW_RECENT));
        }
        break;
    case '/':                       /* 列表即时搜索：进入输入模式 */
        a->searching = 1;
        a->search[0] = 0;

        RebuildView(a);
        SetMsg(a, UI(SEARCH_TIP));
        break;
    case 27:                        /* 非输入态：清搜索，或退出收藏/最近视图 */
        if (a->search[0] != 0)
        {
            ClearSearch(a);
            SetMsg(a, UI(SEARCH_CLEARED));
        }
        else if (a->viewMode != VIEW_ALL)
        {
            SetViewMode(a, VIEW_ALL);
            SetMsg(a, UI(VIEW_ALL));
        }
        break;
    case 'g':
    case 'G':
        AddFolder(a);
        break;
    case 'x':
    case 'X':                       /* 删除当前曲目的歌词文件 */
    case KEY_DELETE:                /* 兼容旧的 Del 键 */
        DeleteCurrentLyrics(a);
        break;
    case 13:
        RequestPlay(a, a->sel, 1);
        break;
    case KEY_UP:                    /* 在过滤视图内逐首选择（信息页也保持选曲） */
        vpos = ViewPos(a, a->sel);
        if (vpos < 0) vpos = 0;
        if (vpos > 0)
        {
            idx = ViewReal(a, vpos - 1);
            if (idx >= 0) a->sel = idx;
        }
        break;
    case KEY_DOWN:
        vpos = ViewPos(a, a->sel);
        if (vpos < 0) vpos = 0;
        if (vpos < ViewCount(a) - 1)
        {
            idx = ViewReal(a, vpos + 1);
            if (idx >= 0) a->sel = idx;
        }
        break;
    case KEY_PGUP:                  /* 在过滤视图内翻页 */
        vpos = ViewPos(a, a->sel);
        if (vpos < 0) vpos = 0;
        vpos -= 8;
        if (vpos < 0) vpos = 0;
        idx = ViewReal(a, vpos);
        if (idx >= 0) a->sel = idx;
        break;
    case KEY_PGDN:
        vpos = ViewPos(a, a->sel);
        if (vpos < 0) vpos = 0;
        vpos += 8;
        if (vpos >= ViewCount(a)) vpos = ViewCount(a) - 1;
        idx = ViewReal(a, vpos);
        if (idx >= 0) a->sel = idx;
        break;
    case KEY_WHEEL_UP:              /* 滚轮：悬停音量标签调音量，否则在列表区滚动 */
    case KEY_WHEEL_DOWN:
        if (InfoTagHit(a, mx, my) == ITAG_VOL)
        {
            TagVolume(a, (key == KEY_WHEEL_UP) ? 10 : -10);
            break;
        }
        if (a->infoView && my >= a->listY && my < a->listY + a->listH &&
            mx >= a->lrcX)
        {
            ScrollBio(a, key == KEY_WHEEL_UP ? -WHEEL_LINES : WHEEL_LINES);
            break;
        }
        if (my >= a->listY && my < a->listY + a->listH &&
            mx >= 0 && mx < a->listW)
        {
            vpos = ViewPos(a, a->sel);
            if (vpos < 0) vpos = 0;
            vpos += (key == KEY_WHEEL_UP) ? -WHEEL_LINES : WHEEL_LINES;
            if (vpos < 0) vpos = 0;
            if (vpos >= ViewCount(a)) vpos = ViewCount(a) - 1;
            idx = ViewReal(a, vpos);
            if (idx >= 0) a->sel = idx;
        }
        break;
    case KEY_LEFT:                  /* 快退 5 秒 */
    {
        int pos = a->player.open ? PlayerPosition(&a->player) : 0;
        pos -= 5000;
        if (pos < 0) pos = 0;
        PlayerSeek(&a->player, pos);
        break;
    }
    case KEY_RIGHT:                 /* 快进 5 秒 */
    {
        int pos = a->player.open ? PlayerPosition(&a->player) : 0;
        int len = a->player.open ? PlayerLength(&a->player) : 0;
        pos += 5000;
        if (len > 0 && pos > len - 1000) pos = len - 1000;
        if (pos < 0) pos = 0;
        PlayerSeek(&a->player, pos);
        break;
    }
    case KEY_HOME:                  /* 首曲 */
        idx = ViewReal(a, 0);
        if (idx >= 0) a->sel = idx;
        break;
    case KEY_END:                   /* 末曲 */
        idx = ViewReal(a, ViewCount(a) - 1);
        if (idx >= 0) a->sel = idx;
        break;
    case KEY_INFO_PGUP:             /* Shift+PgUp：信息页向上翻简介 */
        if (a->infoView) ScrollBio(a, -INFO_PAGE_LINES);
        break;
    case KEY_INFO_PGDN:             /* Shift+PgDn：信息页向下翻简介 */
        if (a->infoView) ScrollBio(a, INFO_PAGE_LINES);
        break;
    case KEY_INFO_HOME:             /* Shift+Home：信息页跳到简介顶部 */
        if (a->infoView) a->wikiScroll = 0;
        break;
    case KEY_INFO_END:              /* Shift+End：信息页跳到简介底部 */
        if (a->infoView) a->wikiScroll = 0x7fffffff;   /* 由 RenderTrackInfo clamp 到底 */
        break;
    case 'j':
    case 'J':                       /* 定位到当前播放曲目并滚动到可见 */
        if (!a->player.open || a->player.path[0] == 0)
        {
            SetMsg(a, UI(NO_CURRENT));
            break;
        }
        idx = FindTrackIndex(a, a->player.path);
        if (idx < 0)
        {
            SetMsg(a, UI(NOT_IN_LIST));
            break;
        }
        /* 曲目可能被搜索/收藏/最近过滤隐藏，先回全部视图让它可见 */
        if (a->viewMode != VIEW_ALL || a->viewIdx != NULL)
            ResetView(a);
        a->sel = idx;              /* Render 焦点跟随会把列表滚动到该项 */
        SetMsg(a, UI(LOCATED));
        break;
    case 'w':
    case 'W':                       /* 歌词 / 曲目信息视图切换 */
        a->infoView = !a->infoView;
        SaveConfig(a);              /* 记住面板显示，下次启动沿用 */
        if (!a->infoView)
        {
            SetMsg(a, UI(META_HIDE));
            break;
        }
        {
            int r = WikiRefresh(a);
            if (r == 0) SetMsg(a, UI(WIKI_NO_ARTIST));
            else if (r == 1) SetMsg(a, UI(META_SHOW));
            else SetMsg(a, UI(WIKI_QUERYING));
        }
        break;
    case '<':                       /* 歌词偏移：提前 500ms */
    case '>':                       /* 歌词偏移：延后 500ms */
        if (key == '<' && a->lrc.offsetMs > -60000) a->lrc.offsetMs -= 500;
        else if (key == '>' && a->lrc.offsetMs < 60000) a->lrc.offsetMs += 500;
        {
            WCHAR msg[96];
            WcsCpy(msg, UI(LRC_OFFSET));
            FormatOffset(a->lrc.offsetMs, msg + WcsLen(msg));
            WcsCatCh(msg, L's');
            WcsCatCh(msg, L']');
            SetMsg(a, msg);
        }
        break;
    case KEY_MOUSE:                 /* 左键按下：信息标签 / 进度条 / 分隔线 / 列表 */
    {
        int tag = InfoTagHit(a, mx, my);
        if (tag >= 0)
        {
            switch (tag)
            {
            case ITAG_PREV:  SkipByMode(a, 0); break;
            case ITAG_PLAY:  TagTogglePlay(a); break;
            case ITAG_NEXT:  SkipByMode(a, 1); break;
            case ITAG_VOL:   TagToggleMute(a); break;
            case ITAG_MODE:  TagCycleMode(a); break;
            case ITAG_AUTO:  TagToggleAuto(a); break;
            case ITAG_FADE:  FadeToggle(a); break;
            case ITAG_SLEEP: TagToggleSleep(a); break;
            case ITAG_VIEW:  TagCycleView(a); break;
            }
            break;
        }
    }
        if (my == 2 && a->player.open)
        {
            WCHAR st[160], at[64], msg[96];
            int x, bw, len, off, target;
            len = PlayerLength(&a->player);
            if (len > 0)
            {

                ProgressText(PlayerPosition(&a->player), len, st);
                ProgressGeom(a, st, &x, &bw);
                if (mx >= x - 1 && mx <= x + bw)
                {
                    off = mx - x;
                    if (off < 0) off = 0;
                    if (off > bw) off = bw;
                    target = off * len / bw;
                    PlayerSeek(&a->player, target);
                    FormatTime(target, at);
                    WcsCpy(msg, UI(JUMP_TO));
                    WcsCat(msg, at);
                    SetMsg(a, msg);
                    break;
                }
            }
        }
        /* 分隔线热区：列 listW ±1，主体纵向范围（含列表头那一行） */
        if (my >= a->listY - 1 && my <= a->listY + a->listH &&
            mx >= a->listW - 1 && mx <= a->listW + 1)
        {
            a->dragging = 1;
            SetMsg(a, UI(DRAG_SEP));
            break;
        }
        visible = a->listH;
        if (my >= a->listY && my < a->listY + visible && mx >= 0 && mx < a->listW)
        {
            idx = ViewReal(a, a->listTop + (my - a->listY));
            if (idx >= 0) a->sel = idx;
        }
        break;
    case KEY_MOUSE_DBL:             /* 双击列表：选中并播放 */
        visible = a->listH;
        if (my >= a->listY && my < a->listY + visible && mx >= 0 && mx < a->listW)
        {
            idx = ViewReal(a, a->listTop + (my - a->listY));
            if (idx >= 0)
            {
                a->sel = idx;

                RequestPlay(a, idx, 1);
            }
        }
        break;
    case KEY_MOUSE_DRAG:            /* 按住左键移动：实时更新分隔线 */
        if (a->dragging)
        {
            int np = SepToPct(a, mx);
            if (np != a->splitPct)
            {
                a->splitPct = np;
                TuiInvalidate(&a->tui);   /* 分栏变化会重排宽字符，强制全帧对齐 */
            }
        }
        break;
    case KEY_MOUSE_UP:              /* 松开：结束拖动并持久化 */
        if (a->dragging)
        {
            a->dragging = 0;
            SaveConfig(a);
            SetMsg(a, UI(SPLIT_SAVED));
        }
        break;
    default:
        break;
    }
}

static int AppMain(void)
{
    App app;
    const WCHAR *cmd;
    WCHAR token[MAX_PATH], startDir[MAX_PATH], curTrack[MAX_PATH];
    int key, mx, my, lastDl, lastWiki;

    ZeroMem(&app, sizeof(App));
    startDir[0] = 0;
    cmd = GetCommandLineW();
    cmd = NextToken(cmd, token, MAX_PATH);
    while (cmd != NULL)
    {
        cmd = NextToken(cmd, token, MAX_PATH);
        if (token[0] == L'-') continue;
        WcsCpy(startDir, token);
    }

    if (!TuiInit(&app.tui)) return 1;
    PlayerInit(&app.player);
    PlaylistInit(&app.pl);
    HistClear(&app);               /* 历史栈初始为空，histPos = -1 */
    ShuffleClear(&app);            /* 洗牌序按需重建 */
    LrcInit(&app.lrc);
    LyricsDl_Init(&app.lyricsDl);
    Wiki_Init(&app.wiki);
    app.mode = MODE_MULP;
    app.lastTick = GetTickCount();
    lastDl = LRC_DL_IDLE;
    lastWiki = WIKI_IDLE;

    LoadConfig(&app);              /* 恢复歌词目录/模式/音量/播放列表 */
    FavLoad(&app);
    RecentLoad(&app);
    StatsLoad(&app);
    InitPlaylist(&app, startDir);
    ResumeLoad(&app);              /* 固定恢复上次曲目与进度；autoResume 只决定是否播放 */

    while (!app.quit && app.tui.rows > 0)
    {
        int got = 0;
        while (TuiPoll(&app.tui, &key, &mx, &my))
        {
            got = 1;
            HandleKey(&app, key, mx, my);
        }
        TuiResize(&app.tui);
        if (!got) Sleep(20);
        {
            int st = LyricsDl_Poll(&app.lyricsDl);
            if (st != lastDl)
            {
                lastDl = st;
                if (st == LRC_DL_READY)
                {
                    /* 候选歌词已到：先预览，用户确认后才写文件 */
                    if (ShowLyricPreview(&app))
                    {
                        if (LyricsDl_Save(&app.lyricsDl))
                        {
                            CurrentTrack(&app, curTrack);
                            if (WcsCmpI(curTrack, app.lyricsDl.track) == 0)
                                TryLoadLrc(&app, app.lyricsDl.track);
                        }
                    }
                    else
                        LyricsDl_Cancel(&app.lyricsDl);
                }
                if (app.lyricsDl.msg[0] != 0) SetMsg(&app, app.lyricsDl.msg);
            }
        }
        {
            int ws = Wiki_Poll(&app.wiki);
            if (ws != lastWiki)
            {
                lastWiki = ws;
                if (ws == WIKI_READY && app.infoView)
                    SetMsg(&app, UI(META_SHOW));
                else if (ws == WIKI_FAIL && app.infoView &&
                         app.wikiRetry < 1 && app.wikiArtist[0] != 0)
                {
                    /* 网络偶发失败时自动重试一次，避免启动瞬间网络未就绪就永久空白 */
                    app.wikiRetry++;
                    WikiRefresh(&app);
                }
            }
        }
        Update(&app);
        {
            int lp = app.player.open ? PlayerPosition(&app.player) + app.lrc.offsetMs : 0;
            if (lp < 0) lp = 0;
            app.lastLrc = LrcIndexAt(&app.lrc, lp);
        }
        Render(&app);
    }


    ResumeSave(&app);              /* 固定功能：记住当前曲目与进度（与自动播放开关无关） */
    SaveConfig(&app);              /* 退出前保存全部状态 */
    FavClear(&app);
    StatsClear(&app);
    LyricsDl_Done(&app.lyricsDl);
    Wiki_Done(&app.wiki);
    LrcDone(&app.lrc);
    if (app.viewIdx != NULL) MemFree(app.viewIdx);
    HistClear(&app);
    ShuffleClear(&app);
    PlaylistDone(&app.pl);
    PlayerDone(&app.player);
    TuiDone(&app.tui);
    return 0;
}

void EntryPoint(void)
{
    static const WCHAR s_lockName[] = L"ConPlayer.SingleInstance.8F3A2D1C";
    HANDLE hLock = NULL;
    const WCHAR *cmd;
    WCHAR token[MAX_PATH];
    int noLock = 0, r;

    /* -n 参数：跳过单实例锁（供 VSCode F5 调试用，避免已有实例导致秒退） */
    cmd = GetCommandLineW();
    if (cmd != NULL)
    {
        cmd = NextToken(cmd, token, MAX_PATH);   /* 跳过程序名自身 */
        while (cmd != NULL)
        {
            cmd = NextToken(cmd, token, MAX_PATH);
            if (token[0] == L'-' &&
                (token[1] == L'n' || token[1] == L'N') && token[2] == 0)
                noLock = 1;
        }
    }

    /* 单实例：命名互斥体。第二个实例拿不到独占权时静默退出，不输出任何文字。
       不 LoadLibrary、不引入新 DLL，全部是 kernel32。 */
    if (!noLock)
    {
        hLock = CreateMutexW(NULL, TRUE, s_lockName);
        if (hLock != NULL && GetLastError() == ERROR_ALREADY_EXISTS)
        {
            CloseHandle(hLock);     /* 非拥有者只关句柄，不 ReleaseMutex */
            ExitProcess(0);
        }
    }

    r = AppMain();

    if (hLock != NULL) CloseHandle(hLock);  /* 拥有者退出，系统自动释放所有权 */
    if (noLock) DebugPause();               /* 调试模式：停住等按键 */
    ExitProcess((UINT)r);
}


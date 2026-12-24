/* ConPlayer - 收藏/最近/续播持久化与视图过滤。 */
#include "app.h"
#include "version.h"
#include "lang.h"

/* ---- 收藏与最近播放：独立 UTF-16LE 文件，不写进主 INI ---- */
#define FAV_CAP_INIT 32
#define FAV_CAP_MAX  65536

const WCHAR *NextToken(const WCHAR *p, WCHAR *out, int len)
{
    int n = 0;
    while (*p == L' ' || *p == L'\t') p++;
    if (*p == 0) return NULL;
    if (*p == L'"')
    {
        p++;
        while (*p != 0 && *p != L'"' && n < len - 1) out[n++] = *p++;
        if (*p == L'"') p++;
    }
    else
    {
        while (*p != 0 && *p != L' ' && *p != L'\t' && n < len - 1)
            out[n++] = *p++;
    }
    out[n] = 0;
    return p;
}

/* ---- 列表即时搜索：过滤视图 ----------------------------------------
   sel 始终是播放列表的真实索引；viewIdx 只服务于显示与光标导航。
   viewIdx == NULL 表示不过滤，此时视图即整个播放列表；非 NULL 且
   viewCount == 0 表示关键词没有匹配项。 */

int ViewCount(App *a)
{
    return (a->viewIdx != NULL) ? a->viewCount : a->pl.count;
}

int ViewReal(App *a, int pos)
{
    if (pos < 0) return -1;
    if (a->viewIdx != NULL)
        return (pos < a->viewCount) ? a->viewIdx[pos] : -1;
    return (pos < a->pl.count) ? pos : -1;
}

int ViewPos(App *a, int real)
{
    int i;
    if (a->viewIdx == NULL) return real;
    for (i = 0; i < a->viewCount; i++)
        if (a->viewIdx[i] == real) return i;
    return -1;
}

/* 读取一条路径，返回后续位置；跳过 CR/LF 与空行 */
static const WCHAR *NextStoredLine(const WCHAR *p, WCHAR *out, int cap)
{
    int n = 0;
    while (*p == L'\r' || *p == L'\n') p++;
    if (*p == 0) return p;
    while (*p != 0 && *p != L'\r' && *p != L'\n')
    {
        if (n < cap - 1) out[n++] = *p;
        p++;
    }
    out[n] = 0;
    return p;
}

/* 读取 UTF-16LE 行文件（跳过 BOM），成功返回可解析的宽串起点并交出 raw 所有权，失败返回 NULL。
   收藏/最近/续播状态共用；调用方解析完对 *raw 执行 MemFree。 */
static const WCHAR *ReadTextLines(const WCHAR *name, void **raw, int *len)
{
    WCHAR path[MAX_PATH];
    const WCHAR *p;
    *raw = NULL;
    *len = 0;
    ExeFilePath(path, name);
    if (!ReadWholeFile(path, raw, len) || *raw == NULL || *len < 2)
    {
        if (*raw != NULL) MemFree(*raw);
        *raw = NULL;
        return NULL;
    }
    p = (const WCHAR *)*raw;
    if (*p == (WCHAR)0xFEFF) p++;
    return p;
}

/* 写 UTF-16LE BOM + 每行一条宽字符串，收藏/最近/续播状态共用 */
static void WriteTextLines(const WCHAR *name, WCHAR **lines, int count)
{
    WCHAR path[MAX_PATH];
    WCHAR *buf;
    int chars = 1, i, k = 0;
    ExeFilePath(path, name);
    for (i = 0; i < count; i++) chars += WcsLen(lines[i]) + 2;
    buf = (WCHAR *)MemAlloc((chars + 1) * (int)sizeof(WCHAR));
    if (buf == NULL) return;
    buf[k++] = (WCHAR)0xFEFF;
    for (i = 0; i < count; i++)
    {
        const WCHAR *s = lines[i];
        while (*s != 0) buf[k++] = *s++;
        buf[k++] = L'\r';
        buf[k++] = L'\n';
    }
    buf[k] = 0;
    WriteWholeFile(path, buf, k * (int)sizeof(WCHAR));
    MemFree(buf);
}

void FavClear(App *a)
{
    int i;
    for (i = 0; i < a->favCount; i++)
        if (a->fav[i] != NULL) MemFree(a->fav[i]);
    if (a->fav != NULL) MemFree(a->fav);
    a->fav = NULL;
    a->favCount = 0;
    a->favCap = 0;
}

int FavContains(App *a, const WCHAR *path)
{
    int i;
    if (path == NULL || path[0] == 0) return 0;
    for (i = 0; i < a->favCount; i++)
        if (WcsCmpI(a->fav[i], path) == 0) return 1;
    return 0;
}

static int FavEnsureCap(App *a)
{
    int newCap;
    WCHAR **grown;
    if (a->favCount < a->favCap) return 1;
    if (a->favCap >= FAV_CAP_MAX) return 0;
    newCap = (a->favCap <= 0) ? FAV_CAP_INIT : a->favCap * 2;
    if (newCap > FAV_CAP_MAX) newCap = FAV_CAP_MAX;
    grown = (WCHAR **)MemRealloc(a->fav, newCap * (int)sizeof(WCHAR *));
    if (grown == NULL) return 0;
    a->fav = grown;
    a->favCap = newCap;
    return 1;
}

static void FavAddRaw(App *a, const WCHAR *path)
{
    WCHAR *dup;
    int n;
    if (path == NULL || path[0] == 0 || FavContains(a, path)) return;
    if (!FavEnsureCap(a)) return;
    n = WcsLen(path);
    dup = (WCHAR *)MemAlloc((n + 1) * (int)sizeof(WCHAR));
    if (dup == NULL) return;
    WcsCpy(dup, path);
    a->fav[a->favCount++] = dup;
}

static void FavSave(App *a)
{

    WriteTextLines(L"conplayer.fav", a->fav, a->favCount);
}

void FavLoad(App *a)
{
    WCHAR line[MAX_PATH];
    void *raw = NULL;
    int len = 0;
    const WCHAR *p = ReadTextLines(L"conplayer.fav", &raw, &len);
    if (p == NULL) return;
    while (*p != 0)
    {
        p = NextStoredLine(p, line, MAX_PATH);
        if (line[0] != 0) FavAddRaw(a, line);
    }
    MemFree(raw);
}

void FavToggle(App *a, const WCHAR *path)
{
    int i;
    if (path == NULL || path[0] == 0) return;
    for (i = 0; i < a->favCount; i++)
    {
        if (WcsCmpI(a->fav[i], path) != 0) continue;
        MemFree(a->fav[i]);
        for (; i < a->favCount - 1; i++) a->fav[i] = a->fav[i + 1];
        a->favCount--;
        FavSave(a);
        SetMsg(a, UI(FAV_REMOVED));
        if (a->viewMode == VIEW_FAV) RebuildView(a);
        return;
    }
    FavAddRaw(a, path);
    FavSave(a);
    SetMsg(a, UI(FAV_ADDED));
    if (a->viewMode == VIEW_FAV) RebuildView(a);
}

void RecentLoad(App *a)
{
    WCHAR line[MAX_PATH];
    void *raw = NULL;
    int len = 0;
    const WCHAR *p;
    a->recentCount = 0;
    p = ReadTextLines(L"conplayer.recent", &raw, &len);
    if (p == NULL) return;
    while (*p != 0 && a->recentCount < RECENT_MAX)
    {
        p = NextStoredLine(p, line, MAX_PATH);
        if (line[0] != 0) WcsCpy(a->recent[a->recentCount++], line);
    }
    MemFree(raw);
}

static void RecentSave(App *a)
{
    WCHAR *ptrs[RECENT_MAX];
    int i;
    for (i = 0; i < a->recentCount; i++) ptrs[i] = a->recent[i];

    WriteTextLines(L"conplayer.recent", ptrs, a->recentCount);
}

void RecentAdd(App *a, const WCHAR *path)
{
    int i;
    if (path == NULL || path[0] == 0) return;
    for (i = 0; i < a->recentCount; i++)
    {
        if (WcsCmpI(a->recent[i], path) != 0) continue;
        for (; i < a->recentCount - 1; i++)
            WcsCpy(a->recent[i], a->recent[i + 1]);
        a->recentCount--;
        break;
    }
    for (i = (a->recentCount < RECENT_MAX ? a->recentCount : RECENT_MAX - 1);
         i > 0; i--)
        WcsCpy(a->recent[i], a->recent[i - 1]);
    if (a->recentCount < RECENT_MAX) a->recentCount++;
    WcsCpy(a->recent[0], path);
    RecentSave(a);
}

/* ---- 播放统计：独立 UTF-16LE 文件，每行 "<路径>\t<次数>\t<上次播放>" ---- */
#define STATS_CAP_INIT 64

static int StatsFind(App *a, const WCHAR *path)
{
    int i;
    if (path == NULL || path[0] == 0) return -1;
    for (i = 0; i < a->statsCount; i++)
        if (WcsCmpI(a->stats[i].path, path) == 0) return i;
    return -1;
}

int StatsCount(App *a, const WCHAR *path)
{
    int idx = StatsFind(a, path);
    return (idx >= 0) ? a->stats[idx].count : 0;
}

const WCHAR *StatsLast(App *a, const WCHAR *path)
{
    int idx = StatsFind(a, path);
    return (idx >= 0 && a->stats[idx].last[0] != 0) ? a->stats[idx].last : L"-";
}

void StatsClear(App *a)
{
    if (a->stats != NULL) MemFree(a->stats);
    a->stats = NULL;
    a->statsCount = 0;
    a->statsCap = 0;
}

static int StatsEnsureCap(App *a)
{
    int newCap;
    PlayStat *grown;
    if (a->statsCount < a->statsCap) return 1;
    if (a->statsCap >= STATS_MAX) return 0;
    newCap = (a->statsCap <= 0) ? STATS_CAP_INIT : a->statsCap * 2;
    if (newCap > STATS_MAX) newCap = STATS_MAX;
    grown = (PlayStat *)MemRealloc(a->stats, newCap * (int)sizeof(PlayStat));
    if (grown == NULL) return 0;
    a->stats = grown;
    a->statsCap = newCap;
    return 1;
}

static void StatsNow(WCHAR *out)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    IntToW2(st.wYear / 100, out);
    IntToW2(st.wYear % 100, out + 2);
    out[4] = L'-';
    IntToW2(st.wMonth, out + 5);
    out[7] = L'-';
    IntToW2(st.wDay, out + 8);
    out[10] = L' ';
    IntToW2(st.wHour, out + 11);
    out[13] = L':';
    IntToW2(st.wMinute, out + 14);
    out[16] = 0;
}

static void StatsSave(App *a)
{
    WCHAR path[MAX_PATH], *buf, num[32];
    int chars = 1, i, k = 0;
    ExeFilePath(path, L"conplayer.stats");
    for (i = 0; i < a->statsCount; i++) chars += WcsLen(a->stats[i].path) + 32;
    buf = (WCHAR *)MemAlloc((chars + 1) * (int)sizeof(WCHAR));
    if (buf == NULL) return;
    buf[k++] = (WCHAR)0xFEFF;
    for (i = 0; i < a->statsCount; i++)
    {
        const WCHAR *s = a->stats[i].path;
        IntToW(a->stats[i].count, num);
        while (*s != 0) buf[k++] = *s++;
        buf[k++] = L'\t';
        s = num;
        while (*s != 0) buf[k++] = *s++;
        buf[k++] = L'\t';
        s = a->stats[i].last;
        while (*s != 0) buf[k++] = *s++;
        buf[k++] = L'\r';
        buf[k++] = L'\n';
    }
    buf[k] = 0;
    WriteWholeFile(path, buf, k * (int)sizeof(WCHAR));
    MemFree(buf);
}

void StatsLoad(App *a)
{
    WCHAR line[MAX_PATH + 64], last[24];
    void *raw = NULL;
    int len = 0, i, t1, t2, cnt, idx;
    const WCHAR *p = ReadTextLines(L"conplayer.stats", &raw, &len);
    if (p == NULL) return;
    while (*p != 0)
    {
        p = NextStoredLine(p, line, MAX_PATH + 64);
        len = WcsLen(line);
        t1 = -1; t2 = -1;
        for (i = len - 1; i >= 0; i--)
        {
            if (line[i] != L'\t') continue;
            if (t2 < 0) t2 = i;
            else { t1 = i; break; }
        }
        if (t1 <= 0 || t2 <= t1 + 1 || t2 >= len - 1) continue;
        line[t2] = 0;
        cnt = AtoiW(line + t1 + 1);
        line[t1] = 0;
        if (cnt <= 0 || line[0] == 0) continue;
        {
            const WCHAR *s = line + t2 + 1;
            int n = 0;
            while (*s != 0 && n < 23) last[n++] = *s++;
            last[n] = 0;
        }
        idx = StatsFind(a, line);
        if (idx < 0)
        {
            if (!StatsEnsureCap(a)) break;
            idx = a->statsCount++;
            WcsCpy(a->stats[idx].path, line);
            a->stats[idx].count = 0;
            a->stats[idx].last[0] = 0;
        }
        a->stats[idx].count += cnt;
        if (WcsCmpI(last, a->stats[idx].last) > 0)
            WcsCpy(a->stats[idx].last, last);
    }
    MemFree(raw);
}

void StatsRecord(App *a, const WCHAR *path)
{
    int idx;
    if (path == NULL || path[0] == 0) return;
    idx = StatsFind(a, path);
    if (idx < 0)
    {
        if (!StatsEnsureCap(a)) return;
        idx = a->statsCount++;
        WcsCpy(a->stats[idx].path, path);
        a->stats[idx].count = 0;
        a->stats[idx].last[0] = 0;
    }
    a->stats[idx].count++;
    StatsNow(a->stats[idx].last);
    StatsSave(a);
}

int FindTrackIndex(App *a, const WCHAR *path)
{
    int i;
    if (path == NULL || path[0] == 0) return -1;
    for (i = 0; i < a->pl.count; i++)
        if (WcsCmpI(a->pl.items[i], path) == 0) return i;
    return -1;
}

void SetViewMode(App *a, int mode)
{
    a->viewMode = mode;
    a->search[0] = 0;
    a->searching = 0;

    RebuildView(a);
}

/* ---- 上次曲目状态：独立 UTF-16LE 文件，两行 = 曲目绝对路径 + 位置(ms) ----
   与收藏/最近播放一样不放主 INI，避免配置读写互相污染。 */
void ResumeSave(App *a)
{
    WCHAR num[32];
    WCHAR *lines[2];

    if (!a->player.open || a->player.path[0] == 0) return;
    IntToW(PlayerPosition(&a->player), num);
    lines[0] = a->player.path;
    lines[1] = num;

    WriteTextLines(L"conplayer.state", lines, 2);
}

/* 恢复上次曲目是固定行为：无论 Y 选项如何，都打开上次曲目、载入歌词、
   定位到保存的进度，并让列表焦点落在它上面。Y（AutoResume）只决定打开后
   是否立即播放——关闭时停在停止态，按空格才从该位置继续。 */

void ResumeLoad(App *a)
{
    WCHAR track[MAX_PATH], num[32];
    void *raw = NULL;
    const WCHAR *p;
    int len = 0, pos, idx;

    p = ReadTextLines(L"conplayer.state", &raw, &len);
    if (p == NULL) return;
    p = NextStoredLine(p, track, MAX_PATH);
    if (track[0] == 0)
    {
        MemFree(raw);
        return;
    }
    NextStoredLine(p, num, 32);
    pos = AtoiW(num);
    MemFree(raw);
    if (pos < 0) pos = 0;

    idx = FindTrackIndex(a, track);
    if (idx < 0) return;   /* 曲目已不在当前列表：静默跳过 */

    /* 固定恢复：切回完整列表、选中该曲目、打开它并跳到保存的进度 */
    SetViewMode(a, VIEW_ALL);
    a->sel = idx;
    a->lastLrc = -1;
    if (a->viewIdx != NULL && ViewPos(a, idx) < 0) ResetView(a);
    if (!PlayerOpen(&a->player, a->pl.items[idx])) return;
    TryLoadLrc(a, a->pl.items[idx]);
    len = PlayerLength(&a->player);
    Meta_Load(&a->meta, a->pl.items[idx], len);
    WikiRefresh(a);                  /* 仅信息页自动更新，歌词页不联网 */
    if (len > 0 && pos >= len) pos = len - 1000;
    if (pos < 0) pos = 0;
    if (pos > 0) PlayerSeek(&a->player, pos);

    /* 恢复的曲目即当前曲目：作为历史和最近播放的起点，切歌语义才连贯 */
    HistPush(a, idx);
    RecentAdd(a, a->pl.items[idx]);

    if (a->autoResume)
    {
        PlayerPlay(&a->player);
        a->playTick = GetTickCount();
        SetMsg(a, UI(RESUMED));
    }
    else
        SetMsg(a, UI(RESUMED_PAUSED));
}

/* 按当前关键词与视图模式重建过滤视图；当前选中不在结果中时落到第一条 */
void RebuildView(App *a)
{
    int i, n = 0, vpos;
    if (a->viewIdx != NULL)
    {
        MemFree(a->viewIdx);
        a->viewIdx = NULL;
    }
    a->viewCount = 0;
    if (a->pl.count <= 0) return;
    if (a->search[0] == 0 && a->viewMode == VIEW_ALL) return;

    a->viewIdx = (int *)MemAlloc(a->pl.count * (int)sizeof(int));
    if (a->viewIdx == NULL)
    {
        SetMsg(a, UI(VIEW_ALLOC_FAIL));
        return;
    }
    if (a->viewMode == VIEW_RECENT)
    {
        for (i = 0; i < a->recentCount && n < a->pl.count; i++)
        {
            WCHAR name[MAX_PATH];
            int real, j, dup = 0;
            real = FindTrackIndex(a, a->recent[i]);
            if (real < 0) continue;
            for (j = 0; j < n; j++)
                if (a->viewIdx[j] == real) { dup = 1; break; }
            if (dup) continue;
            PathName(a->pl.items[real], name, MAX_PATH);
            if (a->search[0] != 0 && !WcsContainI(name, a->search)) continue;
            a->viewIdx[n++] = real;
        }
    }
    else
    {
        for (i = 0; i < a->pl.count; i++)
        {
            WCHAR name[MAX_PATH];
            if (a->viewMode == VIEW_FAV && !FavContains(a, a->pl.items[i]))
                continue;
            PathName(a->pl.items[i], name, MAX_PATH);
            if (a->search[0] != 0 && !WcsContainI(name, a->search))
                continue;
            a->viewIdx[n++] = i;
        }
    }
    a->viewCount = n;

    vpos = ViewPos(a, a->sel);
    if (vpos < 0 && n > 0) a->sel = a->viewIdx[0];
    a->listTop = 0;
}

void ClearSearch(App *a)
{
    a->search[0] = 0;
    a->searching = 0;

    RebuildView(a);
}

void ResetView(App *a)
{
    SetViewMode(a, VIEW_ALL);
}


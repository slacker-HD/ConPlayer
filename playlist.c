/* 播放列表递归扫描。 */
#include "playlist.h"

static const WCHAR *s_exts[] =
{
    L".mp3", L".wma", L".wav", L".ogg", L".aac", L".m4a", L".flac", L".mp2", L".ape", NULL
};

static BOOL IsAudioFile(const WCHAR *name)
{
    int i;
    const WCHAR *dot = NULL;
    const WCHAR *p;
    for (p = name; *p != 0; p++) if (*p == L'.') dot = p;
    if (dot == NULL) return FALSE;
    for (i = 0; s_exts[i] != NULL; i++)
    {
        if (WcsCmpI(dot, s_exts[i]) == 0) return TRUE;
    }
    return FALSE;
}

void PlaylistInit(Playlist *pl)
{
    ZeroMem(pl, sizeof(Playlist));
    pl->capacity = PL_CAP_INIT;
    pl->items = (WCHAR **)MemAlloc(pl->capacity * (int)sizeof(WCHAR *));
    if (pl->items == NULL) pl->capacity = 0;
}

void PlaylistDone(Playlist *pl)
{
    int i;
    if (pl->items != NULL)
    {
        for (i = 0; i < pl->count; i++) MemFree(pl->items[i]);
        MemFree(pl->items);
    }
    ZeroMem(pl, sizeof(Playlist));
}

static int PlaylistAdd(Playlist *pl, const WCHAR *path)
{
    int len;
    WCHAR *copy;
    /* 目录树枚举不会重复返回同一路径，不做 O(n) 全量查重：
       4874 首时这里曾是启动时最大的耗时点（约千万次 CompareStringW）。 */
    if (pl->items == NULL || path == NULL || path[0] == 0) return 0;
    if (pl->count >= pl->capacity)
    {
        int newCap;
        WCHAR **grown;
        if (pl->capacity >= PL_CAP_MAX) return 0;
        newCap = pl->capacity * 2;
        if (newCap > PL_CAP_MAX) newCap = PL_CAP_MAX;
        grown = (WCHAR **)MemRealloc(pl->items, newCap * (int)sizeof(WCHAR *));
        if (grown == NULL) return 0;
        pl->items = grown;
        pl->capacity = newCap;
    }
    len = WcsLen(path);
    copy = (WCHAR *)MemAlloc((len + 1) * (int)sizeof(WCHAR));
    if (copy == NULL) return 0;
    WcsCpy(copy, path);
    pl->items[pl->count++] = copy;
    return 1;
}

/* 排序键是完整文件名（含扩展名），与 PathName 保持一致。 */
static int NameLess(const WCHAR *a, const WCHAR *b)
{
    WCHAR ka[MAX_PATH], kb[MAX_PATH];
    PathName(a, ka, MAX_PATH);
    PathName(b, kb, MAX_PATH);
    return WcsCmpI(ka, kb) < 0;
}

static void QSortItems(WCHAR **v, int lo, int hi)
{
    while (lo < hi)
    {
        int i = lo, j = hi;
        WCHAR *pivot = v[lo + (hi - lo) / 2];
        while (i <= j)
        {
            while (NameLess(v[i], pivot)) i++;
            while (NameLess(pivot, v[j])) j--;
            if (i <= j)
            {
                WCHAR *tmp = v[i];
                v[i] = v[j];
                v[j] = tmp;
                i++;
                j--;
            }
        }
        /* 总对较小区间递归，大区间用循环，避免深栈 */
        if (j - lo < hi - i)
        {
            if (lo < j) QSortItems(v, lo, j);
            lo = i;
        }
        else
        {
            if (i < hi) QSortItems(v, i, hi);
            hi = j;
        }
    }
}

void PlaylistSort(Playlist *pl)
{
    if (pl->count > 1) QSortItems(pl->items, 0, pl->count - 1);
}

int PlaylistAddUnique(Playlist *pl, const WCHAR *path)
{
    int i;
    if (pl->items == NULL || path == NULL || path[0] == 0) return 0;
    for (i = 0; i < pl->count; i++)
        if (WcsCmpI(pl->items[i], path) == 0) return 0;
    return PlaylistAdd(pl, path);
}

int PlaylistScanDir(Playlist *pl, const WCHAR *dir)
{
    WCHAR pattern[MAX_PATH], full[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    int added = 0;

    PathJoin(pattern, MAX_PATH, dir, L"*.*");
    h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do
    {
        if (WcsCmpI(fd.cFileName, L".") == 0 ||
            WcsCmpI(fd.cFileName, L"..") == 0)
            continue;
        PathJoin(full, MAX_PATH, dir, fd.cFileName);
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            added += PlaylistScanDir(pl, full);
        }
        else if (IsAudioFile(fd.cFileName))
        {
            added += PlaylistAdd(pl, full);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return added;
}

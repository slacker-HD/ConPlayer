/* 网易云歌词下载：只做业务逻辑，HTTP/JSON 由 http.c 与 json.c 负责。 */
#include "lyrics_dl.h"
#include "http.h"
#include "json.h"
#include "lang.h"
#include "meta.h"

#define DL_HOST L"music.163.com"
#define DL_PORT 80

static const WCHAR s_userAgent[] = L"NetEaseLyric/1.0";
static const WCHAR s_headers[] =
    L"User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) "
    L"AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0 Safari/537.36\r\n"
    L"Referer: https://music.163.com/\r\n"
    L"Accept: application/json\r\n";

/* ---------- text scoring / metadata ---------- */

static int ScoreText(const WCHAR *search, const WCHAR *cand)
{
    int score = 0;
    if (search == NULL || search[0] == 0 || cand == NULL || cand[0] == 0) return 0;
    if (WcsCmpI(search, cand) == 0) score += 100;
    else if (WcsContainI(cand, search)) score += 50;
    else if (WcsContainI(search, cand)) score += 30;
    return score;
}

static void WShiftLeft(WCHAR *s, int from)
{
    int i = 0;
    while (s[from] != 0) s[i++] = s[from++];
    s[i] = 0;
}

static void CopyRange(WCHAR *dst, int dstLen, const WCHAR *src, int len)
{
    int i;
    if (dstLen <= 0) return;
    if (len > dstLen - 1) len = dstLen - 1;
    for (i = 0; i < len; i++) dst[i] = src[i];
    dst[len] = 0;
}

/* 复用统一标签解析；缺失字段再从「歌手 - 标题」文件名补全。 */
static void ExtractMeta(const WCHAR *path,
                        WCHAR *artist, int artistLen,
                        WCHAR *title, int titleLen)
{
    TrackMeta m;
    WCHAR base[MAX_PATH], left[256], right[256];
    int i, len, dot = -1, dash = -1;

    artist[0] = 0;
    title[0] = 0;
    Meta_Load(&m, path, 0);
    if (m.artist[0] != 0) CopyRange(artist, artistLen, m.artist, WcsLen(m.artist));
    if (m.title[0] != 0) CopyRange(title, titleLen, m.title, WcsLen(m.title));
    if (artist[0] != 0 && title[0] != 0) return;

    PathName(path, base, MAX_PATH);
    for (i = 0; base[i] != 0; i++) if (base[i] == L'.') dot = i;
    if (dot > 0) base[dot] = 0;

    i = 0;
    while (base[i] >= L'0' && base[i] <= L'9') i++;
    len = WcsLen(base);
    if (i > 0 && i < len &&
        (base[i] == L'.' || base[i] == L'-' || base[i] == L' ' || base[i] == L'_'))
    {
        i++;
        while (base[i] == L' ' || base[i] == L'_') i++;
        WShiftLeft(base, i);
    }
    for (i = 0; base[i] != 0; i++) if (base[i] == L'_') base[i] = L' ';

    for (i = 1; base[i] != 0; i++)
    {
        if (base[i] == L'-') { dash = i; break; }
    }
    if (dash > 0)
    {
        CopyRange(left, 256, base, dash);
        CopyRange(right, 256, base + dash + 1, WcsLen(base + dash + 1));
        WcsTrim(left);
        WcsTrim(right);
        if (left[0] != 0 && right[0] != 0)
        {
            if (artist[0] == 0) CopyRange(artist, artistLen, left, WcsLen(left));
            if (title[0] == 0) CopyRange(title, titleLen, right, WcsLen(right));
        }
    }
    if (title[0] == 0)
    {
        WcsTrim(base);
        CopyRange(title, titleLen, base, WcsLen(base));
    }
    WcsTrim(artist);
    WcsTrim(title);
}

static int NumToA(DWORDLONG v, char *out)
{
    char tmp[32];
    int n = 0, i;
    if (v == 0) tmp[n++] = '0';
    while (v > 0)
    {
        tmp[n++] = (char)('0' + (v % 10));
        v /= 10;
    }
    for (i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    out[n] = 0;
    return n;
}

/* ---------- NetEase API work ---------- */

/* 把搜索结果逐条解析为候选；歌名/艺人完全匹配权重最高，包含次之。 */
static int ParseSearch(const char *json, int len,
                       const WCHAR *artist, const WCHAR *title,
                       LyricCand *out)
{
    JVal root, result, songs, song;
    int cursor = 0, n = 0;

    ZeroMem(out, LRC_DL_MAX * sizeof(LyricCand));
    JValMake(&root, json, len);
    if (!JObjectFind(root, "result", &result)) return 0;
    if (!JObjectFind(result, "songs", &songs)) return 0;

    while (JArrayNext(songs, &cursor, &song) && n < LRC_DL_MAX)
    {
        JVal idv, namev, artistsv, arv;
        WCHAR name[256], aname[256], firstArtist[256];
        DWORDLONG id;
        int score, ac;

        if (!JObjectFind(song, "id", &idv)) continue;
        id = JNumberUInt(idv);
        if (id == 0) continue;

        name[0] = 0;
        if (JObjectFind(song, "name", &namev)) JStringW(namev, name, 256);
        score = ScoreText(title, name);

        artistsv.s = NULL;
        artistsv.len = 0;
        if (!JObjectFind(song, "artists", &artistsv))
            JObjectFind(song, "ar", &artistsv);
        ac = 0;
        firstArtist[0] = 0;
        while (JArrayNext(artistsv, &ac, &arv))
        {
            JVal an;
            aname[0] = 0;
            if (JObjectFind(arv, "name", &an) && JStringW(an, aname, 256))
            {
                if (firstArtist[0] == 0)
                    CopyRange(firstArtist, 256, aname, WcsLen(aname));
                score += ScoreText(artist, aname);
            }
        }

        out[n].id = id;
        out[n].score = score;
        CopyRange(out[n].name, 128, name, WcsLen(name));
        CopyRange(out[n].artist, 128, firstArtist, WcsLen(firstArtist));
        n++;
    }
    return n;
}

/* 按匹配分降序；有匹配时只保留有分数的，全无匹配时留少量兜底。 */
static int SortCands(LyricCand *c, int n)
{
    int i, j, keep = 0;
    for (i = 1; i < n; i++)
    {
        LyricCand tmp = c[i];
        for (j = i; j > 0 && c[j - 1].score < tmp.score; j--)
            c[j] = c[j - 1];
        c[j] = tmp;
    }
    for (i = 0; i < n; i++) if (c[i].score > 0) keep = i + 1;
    if (keep == 0 && n > 3) keep = 3;
    return keep;
}

/* 去掉没有可用歌词的候选，保留顺序。 */
static int CompactCands(LyricCand *c, int n)
{
    int i, k = 0;
    for (i = 0; i < n; i++)
    {
        if (c[i].text == NULL) continue;
        if (k != i)
        {
            c[k] = c[i];
            c[i].text = NULL;   /* 源槽位交出所有权，避免 ClearCands 重复释放 */
            c[i].len = 0;
        }
        k++;
    }
    return k;
}

/* 优先级：原文 > 翻译 > 逐字；tagOut 返回来源索引 0/1/2。 */
static char *ExtractLyric(const char *json, int len, int *tagOut)
{
    static const char *keys[] = { "lrc", "tlyric", "klyric", NULL };
    JVal root, obj, lyric;
    int i;

    if (tagOut != NULL) *tagOut = -1;
    JValMake(&root, json, len);
    for (i = 0; keys[i] != NULL; i++)
    {
        char *s;
        if (!JObjectFind(root, keys[i], &obj)) continue;
        if (!JObjectFind(obj, "lyric", &lyric)) continue;
        s = JStringUtf8(lyric);
        if (s != NULL && s[0] != 0)
        {
            if (tagOut != NULL) *tagOut = i;
            return s;
        }
        if (s != NULL) MemFree(s);
    }
    return NULL;
}

static void ClearCands(LyricsDl *d)
{
    int i;
    for (i = 0; i < LRC_DL_MAX; i++)
    {
        if (d->cands[i].text != NULL)
        {
            MemFree(d->cands[i].text);
            d->cands[i].text = NULL;
        }
        d->cands[i].len = 0;
    }
    d->count = 0;
    d->selected = 0;
}

static BOOL SaveLyricFile(const WCHAR *track, const WCHAR *lrcDir,
                          const char *lrc, int len)
{
    WCHAR name[MAX_PATH], dir[MAX_PATH], path[MAX_PATH];
    unsigned char *data;
    int i;
    BOOL ok;

    if (lrc == NULL || len <= 0) return FALSE;
    LrcNameFor(track, name);
    if (lrcDir[0] != 0) WcsCpy(dir, lrcDir);
    else PathDir(track, dir, MAX_PATH);
    PathJoin(path, MAX_PATH, dir, name);

    data = (unsigned char *)MemAlloc(len + 3);
    if (data == NULL) return FALSE;
    data[0] = 0xEF;
    data[1] = 0xBB;
    data[2] = 0xBF;
    for (i = 0; i < len; i++) data[i + 3] = (unsigned char)lrc[i];
    ok = WriteWholeFile(path, data, len + 3);
    MemFree(data);
    return ok;
}

static void SetDlMsg(LyricsDl *d, const WCHAR *s)
{
    WcsCpy(d->msg, s);
}

static void SetDlMsgName(LyricsDl *d, const WCHAR *prefix, const WCHAR *name)
{
    int n = 0;
    while (prefix[n] != 0 && n < 159) { d->msg[n] = prefix[n]; n++; }
    while (name[0] != 0 && n < 159) { d->msg[n] = name[0]; name++; n++; }
    d->msg[n] = 0;
}

/* 阶段一：搜索并把多条歌词取到内存，不写文件。完成后进入 READY 等用户选择确认。 */
static DWORD WINAPI FetchThread(LPVOID param)
{
    LyricsDl *d = (LyricsDl *)param;
    WCHAR track[MAX_PATH];
    WCHAR artist[128], title[128], queryW[320], num[16];
    char queryUtf8[1024], encoded[1536], path[2048], idText[32];
    char *body = NULL, *lyric = NULL;
    const char *json;
    int tag;
    int bodyLen = 0, jsonLen, i, n, ok = 0;

    WcsCpy(track, d->track);
    ExtractMeta(track, artist, 128, title, 128);
    if (title[0] == 0)
    {
        SetDlMsg(d, UI(DL_NO_META));
        goto done;
    }

    queryW[0] = 0;
    if (artist[0] != 0)
    {
        WcsCpy(queryW, artist);
        WcsCatCh(queryW, L' ');
    }
    WcsCat(queryW, title);
    if (!WideToMulti(CP_UTF8, queryW, queryUtf8, sizeof(queryUtf8)))
    {
        SetDlMsg(d, UI(DL_ENCODE_FAIL));
        goto done;
    }
    HttpUrlEncode(queryUtf8, encoded, sizeof(encoded));
    AStrCpy(path, sizeof(path),
            "/api/search/get/web?csrf_token=&hlpretag=&hlposttag=&s=");
    AStrCat(path, sizeof(path), encoded);
    AStrCat(path, sizeof(path), "&type=1&offset=0&total=true&limit=8");

    body = HttpGet(DL_HOST, DL_PORT, path, s_userAgent, s_headers, &bodyLen);
    if (body == NULL || bodyLen <= 0)
    {
        SetDlMsg(d, UI(DL_SEARCH_FAIL));
        goto done;
    }
    json = body;
    jsonLen = bodyLen;
    if (jsonLen >= 3 && (unsigned char)json[0] == 0xEF &&
        (unsigned char)json[1] == 0xBB && (unsigned char)json[2] == 0xBF)
    {
        json += 3;
        jsonLen -= 3;
    }
    n = ParseSearch(json, jsonLen, artist, title, d->cands);
    MemFree(body);
    body = NULL;
    if (n == 0)
    {
        SetDlMsg(d, UI(DL_NO_MATCH));
        goto done;
    }
    n = SortCands(d->cands, n);

    for (i = 0; i < n; i++)
    {
        NumToA(d->cands[i].id, idText);
        AStrCpy(path, sizeof(path), "/api/song/lyric?os=pc&id=");
        AStrCat(path, sizeof(path), idText);
        AStrCat(path, sizeof(path), "&lv=-1&kv=-1&tv=-1");
        body = HttpGet(DL_HOST, DL_PORT, path, s_userAgent, s_headers, &bodyLen);
        if (body == NULL || bodyLen <= 0) continue;
        json = body;
        jsonLen = bodyLen;
        if (jsonLen >= 3 && (unsigned char)json[0] == 0xEF &&
            (unsigned char)json[1] == 0xBB && (unsigned char)json[2] == 0xBF)
        {
            json += 3;
            jsonLen -= 3;
        }
        tag = -1;
        lyric = ExtractLyric(json, jsonLen, &tag);
        if (lyric != NULL)
        {
            d->cands[i].text = lyric;
            d->cands[i].len = AStrLen(lyric);
            lyric = NULL;
            if (tag >= 0)
                WcsCpy(d->cands[i].sourceTag,
                       tag == 0 ? UI(SRC_ORIGINAL) :
                       (tag == 1 ? UI(SRC_TRANSLATION) : UI(SRC_KARAOKE)));
        }
        MemFree(body);
        body = NULL;
    }

    n = CompactCands(d->cands, n);
    if (n == 0)
    {
        SetDlMsg(d, UI(DL_NO_LRC));
        goto done;
    }
    d->count = n;
    d->selected = 0;
    IntToW(n, num);
    WcsCpy(d->msg, UI(DL_FOUND));
    WcsCat(d->msg, num);
    WcsCat(d->msg, UI(DL_FOUND_SUFFIX));
    ok = 1;

done:
    if (lyric != NULL) MemFree(lyric);
    if (body != NULL) MemFree(body);
    if (!ok) ClearCands(d);
    InterlockedExchange(&d->state,
                        ok ? LRC_DL_READY : LRC_DL_FAIL);
    return 0;
}

/* ---------- public API ---------- */

void LyricsDl_Init(LyricsDl *d)
{
    ZeroMem(d, sizeof(LyricsDl));
}

void LyricsDl_Done(LyricsDl *d)
{
    if (d->hThread != NULL)
    {
        WaitForSingleObject(d->hThread, 2000);
        CloseHandle(d->hThread);
        d->hThread = NULL;
    }
    ClearCands(d);
    InterlockedExchange(&d->state, LRC_DL_IDLE);
}

BOOL LyricsDl_Fetch(LyricsDl *d, const WCHAR *track, const WCHAR *lrcDir)
{
    if (track == NULL || track[0] == 0) return FALSE;
    if (InterlockedCompareExchange(&d->state, LRC_DL_RUNNING,
                                   LRC_DL_RUNNING) == LRC_DL_RUNNING)
        return FALSE;

    ClearCands(d);
    if (d->hThread != NULL)
    {
        CloseHandle(d->hThread);
        d->hThread = NULL;
    }
    WcsCpy(d->track, track);
    if (lrcDir != NULL) WcsCpy(d->lrcDir, lrcDir);
    else d->lrcDir[0] = 0;
    SetDlMsg(d, UI(LRC_SEARCHING));
    InterlockedExchange(&d->state, LRC_DL_RUNNING);
    d->hThread = CreateThread(NULL, 0, FetchThread, d, 0, NULL);
    if (d->hThread == NULL)
    {
        SetDlMsg(d, UI(DL_CANT_THREAD));
        InterlockedExchange(&d->state, LRC_DL_FAIL);
        return FALSE;
    }
    return TRUE;
}

BOOL LyricsDl_Save(LyricsDl *d)
{
    WCHAR name[MAX_PATH];
    LyricCand *c;
    BOOL ok;

    if ((int)InterlockedCompareExchange(&d->state, 0, 0) != LRC_DL_READY)
        return FALSE;
    if (d->count <= 0 || d->selected < 0 || d->selected >= d->count) return FALSE;
    c = &d->cands[d->selected];
    if (c->text == NULL || c->len <= 0) return FALSE;

    ok = SaveLyricFile(d->track, d->lrcDir, c->text, c->len);
    if (ok)
    {
        LrcNameFor(d->track, name);
        SetDlMsgName(d, UI(DL_SAVED), name);
    }
    else
    {
        SetDlMsg(d, UI(DL_SAVE_FAIL));
    }
    ClearCands(d);
    InterlockedExchange(&d->state, ok ? LRC_DL_OK : LRC_DL_FAIL);
    return ok;
}

void LyricsDl_Cancel(LyricsDl *d)
{
    ClearCands(d);
    SetDlMsg(d, UI(DL_CANCELLED));
    InterlockedExchange(&d->state, LRC_DL_IDLE);
}

void LyricsDl_Select(LyricsDl *d, int index)
{
    if (d->count <= 0) return;
    if (index < 0) index = 0;
    if (index >= d->count) index = d->count - 1;
    d->selected = index;
}

int LyricsDl_Poll(LyricsDl *d)
{
    return (int)InterlockedCompareExchange(&d->state, 0, 0);
}

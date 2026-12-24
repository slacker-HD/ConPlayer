/* 歌手百科查询：酷我优先，百度百科兜底；支持名称排版归一化与合作歌手拆分。 */
#include "wiki.h"
#include "http.h"
#include "json.h"

#define KW_HOST          L"search.kuwo.cn"
#define KW_PORT          80
#define WIKI_PATH_MAX    2048
#define WIKI_JSON_PATH   1200
#define CAND_NAME_MAX    128
#define CAND_MAX         6

static const WCHAR s_ua[] = L"Mozilla/5.0";
/* 不要加 Referer：酷我带 Referer 时会返回空结果，不带才有数据 */
static const WCHAR s_headers[] = L"User-Agent: Mozilla/5.0\r\n";

/* 每次查询独立携带代号，过期线程的结果直接丢弃，快速切歌不会串行等待。 */
typedef struct
{
    WikiInfo *w;
    LONG gen;
    WCHAR artist[WIKI_NAME_MAX];
} WikiJob;

/* 从酷我 KV 文本（GBK）里取指定 key 的值并转成 WCHAR。
   longest=1 时取最长的一条：长简介会被拆成多条 desc= 行、内容逐段变长。 */
static void KvGet(const char *text, int len, const char *key, WCHAR *dst, int dstLen, int longest)
{
    int i, lineStart = 0, keyLen = AStrLen(key);
    int best = -1, bestLen = 0;
    dst[0] = 0;
    for (i = 0; i <= len; i++)
    {
        if (i == len || text[i] == '\n' || text[i] == '\r')
        {
            int lineLen = i - lineStart;
            if (lineLen > keyLen + 1 &&
                text[lineStart] == key[0] &&
                AStrEqN(text + lineStart, key, keyLen) &&
                text[lineStart + keyLen] == '=')
            {
                int vLen = lineLen - keyLen - 1;
                if (!longest || vLen > bestLen)
                {
                    best = lineStart + keyLen + 1;
                    bestLen = vLen;
                    if (!longest) break;
                }
            }
            lineStart = i + 1;
        }
    }
    if (best >= 0 && bestLen > 0)
    {
        char *tmp = (char *)MemAlloc(bestLen + 1);
        if (tmp != NULL)
        {
            memcpy(tmp, text + best, bestLen);
            tmp[bestLen] = 0;
            MultiToWide(CP_ACP, tmp, dst, dstLen);
            WcsTrim(dst);
            MemFree(tmp);
        }
    }
}

/* 规范化歌手名：去掉 & 两侧空格、压缩连续空格；ampToYu=1 时把 & 换成「与」。
   标签里「小娟 & 山谷里的居民」与百科条目「小娟&山谷里的居民」常只差排版空格。 */
static void NormName(const WCHAR *src, WCHAR *dst, int dstLen, int ampToYu)
{
    int i = 0, o = 0, len = WcsLen(src);
    while (i < len && o < dstLen - 1)
    {
        WCHAR c = src[i];
        if (c == L' ' || c == L'\t')
        {
            if (o > 0 && (dst[o - 1] == L'&' || dst[o - 1] == L'＆')) { i++; continue; }
            if (i + 1 < len && (src[i + 1] == L'&' || src[i + 1] == L'＆')) { i++; continue; }
            if (o > 0 && dst[o - 1] == L' ') { i++; continue; }
            dst[o++] = L' ';
            i++;
            continue;
        }
        if (ampToYu && (c == L'&' || c == L'＆'))
        {
            while (i + 1 < len && (src[i + 1] == L' ' || src[i + 1] == L'\t')) i++;
            dst[o++] = L'与';
            i++;
            continue;
        }
        dst[o++] = c;
        i++;
    }
    dst[o] = 0;
    WcsTrim(dst);
}

/* 查询候选：前 whole 个是整体名写法，之后是拆分出的单个歌手。 */
typedef struct
{
    WCHAR c[CAND_MAX][CAND_NAME_MAX];
    int whole;
    int count;
} WikiCands;

static void CandAdd(WikiCands *s, const WCHAR *name)
{
    int i, len;
    if (name == NULL || s->count >= CAND_MAX) return;
    len = WcsLen(name);
    if (len < 2) return;
    for (i = 0; i < s->count; i++)
        if (WcsCmpI(s->c[i], name) == 0) return;
    WcsCpy(s->c[s->count++], name);
}

static int IsSep(WCHAR ch)
{
    return ch == L'&' || ch == L'＆' || ch == L',' || ch == L'，' ||
           ch == L'、' || ch == L'/' || ch == L'与' || ch == L'和';
}

/* 生成查询候选：整体名（原样/规范化/&→与）+ 按合作分隔符拆出的单个歌手。
   合作曲目常只在单歌手名下收录百科（如 Mariah Carey & Whitney Houston）。 */
static void NameCands(const WCHAR *artist, WikiCands *s)
{
    WCHAR norm[CAND_NAME_MAX], yu[CAND_NAME_MAX], part[CAND_NAME_MAX];
    int i, start = 0, o;
    ZeroMem(s, sizeof(*s));
    CandAdd(s, artist);
    NormName(artist, norm, CAND_NAME_MAX, 0);
    NormName(artist, yu, CAND_NAME_MAX, 1);
    CandAdd(s, norm);
    CandAdd(s, yu);
    s->whole = s->count;

    for (i = 0; i <= (int)WcsLen(artist) && s->count < CAND_MAX; i++)
    {
        if (artist[i] != 0 && !IsSep(artist[i])) continue;
        o = 0;
        while (start < i && o < CAND_NAME_MAX - 1) part[o++] = artist[start++];
        part[o] = 0;
        WcsTrim(part);      /* 只去首尾空格，保留英文单词间的空格 */
        CandAdd(s, part);
        start = i + 1;
    }
}

static void AppendStr(WCHAR *dst, int cap, const WCHAR *src)
{
    int n = WcsLen(dst), i = 0;
    while (src[i] != 0 && n < cap - 1) dst[n++] = src[i++];
    dst[n] = 0;
}

/* 多位歌手的简介拼接：每段前加【歌手名】，用换行隔开（WrapText 会跳过 CR/LF）。 */
static void AppendBio(WikiInfo *dst, const WCHAR *name, const WCHAR *bio)
{
    int cap = WIKI_DESC_MAX;
    if (bio[0] == 0) return;
    if (dst->desc[0] != 0) AppendStr(dst->desc, cap, L"\r\n");
    AppendStr(dst->desc, cap, L"\x3010");
    AppendStr(dst->desc, cap, name);
    AppendStr(dst->desc, cap, L"\x3011");
    AppendStr(dst->desc, cap, bio);
}

/* 酷我的「未知」「-」等占位值不代表真实档案，清掉避免显示「出生地：未知」。 */
static void CleanPlaceholder(WCHAR *s)
{
    if (WcsCmpI(s, L"未知") == 0 || WcsCmpI(s, L"unknown") == 0 ||
        WcsCmpI(s, L"-") == 0 || WcsCmpI(s, L"无") == 0)
        s[0] = 0;
}

static void CleanWikiFields(WikiInfo *w)
{
    CleanPlaceholder(w->desc);
    CleanPlaceholder(w->birthday);
    CleanPlaceholder(w->birthplace);
    CleanPlaceholder(w->constellation);
    CleanPlaceholder(w->country);
    CleanPlaceholder(w->alias);
    CleanPlaceholder(w->similar);
}

/* 酷我 JSON 接口对部分英文名返回空壳；用 KV 搜索接口兜底（GBK 编码）。 */
static void KvFallback(WikiInfo *w, const char *encName)
{
    char path[WIKI_PATH_MAX], *body;
    int len = 0;
    WCHAR kvArtist[WIKI_NAME_MAX], want[WIKI_NAME_MAX], got[WIKI_NAME_MAX];
    AStrCpy(path, sizeof(path), "/r.s?all=");
    AStrCat(path, sizeof(path), encName);
    AStrCat(path, sizeof(path), "&ft=artist&mobi=1");
    body = HttpGet(KW_HOST, KW_PORT, path, s_ua, s_headers, &len);
    if (body == NULL || len <= 0)
    {
        if (body != NULL) MemFree(body);
        return;
    }
    /* 模糊搜索可能命中别的艺人，核对 ARTIST 后再采用，避免串味简介 */
    KvGet(body, len, "ARTIST", kvArtist, WIKI_NAME_MAX, 0);
    NormName(w->artist, want, WIKI_NAME_MAX, 0);
    NormName(kvArtist, got, WIKI_NAME_MAX, 0);
    if (got[0] != 0 && WcsCmpI(got, want) != 0)
    {
        MemFree(body);
        return;
    }
    if (w->desc[0] == 0) KvGet(body, len, "desc", w->desc, WIKI_DESC_MAX, 1);
    if (w->country[0] == 0) KvGet(body, len, "COUNTRY", w->country, 64, 0);
    if (w->alias[0] == 0) KvGet(body, len, "AARTIST", w->alias, 64, 0);
    MemFree(body);
    CleanWikiFields(w);
}

/* 百度百科同名词条可能是计算机/动画等非音乐条目，用音乐关键词过滤避免串味。 */
static int LooksMusic(const WCHAR *s)
{
    static const WCHAR *kw[] = {
        L"乐队", L"歌手", L"音乐", L"专辑", L"演唱", L"乐团", L"主唱",
        L"组合", L"唱片", L"说唱", L"合唱", L"歌曲", L"吉他", L"贝斯",
        L"band", L"singer", L"music", L"album", L"song", L"vocal",
        L"musician", L"guitar", L"rock", L"metal", L"pop", L"jazz",
        L"composer", L"rap", L"punk", L"folk", L"orchestra"
    };
    int i;
    for (i = 0; i < (int)(sizeof(kw) / sizeof(kw[0])); i++)
        if (WcsContainI(s, kw[i])) return 1;
    return 0;
}

/* 酷我也没有简介时用百度百科卡片接口兜底（HTTPS，UTF-8 JSON），
   对冷门乐队与外文歌手覆盖更全。 */
static void BaikeFallback(WikiInfo *w, const char *encName)
{
    char path[WIKI_PATH_MAX], *body;
    int len = 0;
    JVal root, v;

    AStrCpy(path, sizeof(path), "/api/openapi/BaikeLemmaCardApi?scope=103&format=json&appid=379020&bk_key=");
    AStrCat(path, sizeof(path), encName);
    AStrCat(path, sizeof(path), "&bk_length=600");
    body = HttpGet(L"baike.baidu.com", 443, path, s_ua, s_headers, &len);
    if (body == NULL || len <= 0)
    {
        if (body != NULL) MemFree(body);
        return;
    }
    JValMake(&root, body, len);
    if (JObjectFind(root, "abstract", &v)) JStringW(v, w->desc, WIKI_DESC_MAX);
    if (w->desc[0] == 0 && JObjectFind(root, "desc", &v))
        JStringW(v, w->desc, WIKI_DESC_MAX);
    MemFree(body);
    if (!LooksMusic(w->desc)) w->desc[0] = 0;
    CleanWikiFields(w);
}

/* 酷我歌手档案 JSON：已填字段不覆盖，允许多个候选名互补。
   返回 1 表示命中真实艺人条目（有简介/相似歌手/歌曲数），用于避免把固定组合拆成两人。 */
static int QueryKuwoJson(WikiInfo *tmp, const char *enc)
{
    char path[WIKI_JSON_PATH], *body;
    int len = 0, real = 0;
    JVal root, v;

    AStrCpy(path, sizeof(path), "/r.s?stype=artistinfo&artist=");
    AStrCat(path, sizeof(path), enc);
    AStrCat(path, sizeof(path), "&mobi=1");
    body = HttpGet(KW_HOST, KW_PORT, path, s_ua, s_headers, &len);
    if (body == NULL || len <= 0)
    {
        if (body != NULL) MemFree(body);
        return 0;
    }
    JValMake(&root, body, len);
    if (tmp->desc[0] == 0 && JObjectFind(root, "desc", &v)) JStringW(v, tmp->desc, WIKI_DESC_MAX);
    if (tmp->birthday[0] == 0 && JObjectFind(root, "birthday", &v)) JStringW(v, tmp->birthday, 64);
    if (tmp->birthplace[0] == 0 && JObjectFind(root, "birthplace", &v)) JStringW(v, tmp->birthplace, 64);
    if (tmp->constellation[0] == 0 && JObjectFind(root, "constellation", &v)) JStringW(v, tmp->constellation, 32);
    if (tmp->country[0] == 0 && JObjectFind(root, "country", &v)) JStringW(v, tmp->country, 64);
    if (tmp->alias[0] == 0 && JObjectFind(root, "oname", &v)) JStringW(v, tmp->alias, 64);
    if (tmp->similar[0] == 0 && JObjectFind(root, "similar", &v)) JStringW(v, tmp->similar, 256);
    if (tmp->desc[0] != 0 || tmp->similar[0] != 0 ||
        (JObjectFind(root, "musicnum", &v) && JNumberUInt(v) > 0))
        real = 1;
    MemFree(body);
    CleanWikiFields(tmp);
    return real;
}

/* 用单个候选名查询：酷我 JSON 优先；useFallback=1 时仍无简介再走 KV 与百度。
   已填字段不会被覆盖，便于多个候选互相补全。
   wholeHit 非 NULL 时回传酷我是否命中真实艺人条目（固定组合判据）。 */
static void QueryCandidate(WikiInfo *dst, const WCHAR *name, int useFallback, int *wholeHit)
{
    char utf8[512], enc[1024];
    ZeroMem(utf8, sizeof(utf8));
    ZeroMem(enc, sizeof(enc));
    if (!WideToMulti(CP_UTF8, name, utf8, (int)sizeof(utf8))) return;
    HttpUrlEncode(utf8, enc, (int)sizeof(enc));
    if (QueryKuwoJson(dst, enc) && wholeHit != NULL) *wholeHit = 1;
    if (useFallback && dst->desc[0] == 0)
    {
        KvFallback(dst, enc);
        if (dst->desc[0] == 0) BaikeFallback(dst, enc);
    }
}

/* 整体名查询：先只走快的酷我 JSON，全空再逐一走 KV + 百度；拿到简介即停。
   返回酷我是否确认这是真实艺人/组合条目。 */
static int QueryWholeNames(WikiInfo *tmp, const WikiCands *c)
{
    int i, hit = 0;
    for (i = 0; i < c->whole && tmp->desc[0] == 0; i++)
        QueryCandidate(tmp, c->c[i], 0, &hit);
    for (i = 0; i < c->whole && tmp->desc[0] == 0; i++)
        QueryCandidate(tmp, c->c[i], 1, &hit);
    return hit;
}

/* 合作歌手：整体名查不到时逐位查询，简介加【歌手名】前缀拼接，
   档案字段取第一位非空结果。 */
static void QuerySplitMembers(WikiInfo *tmp, const WikiCands *c)
{
    int i;
    for (i = c->whole; i < c->count; i++)
    {
        WikiInfo one;
        ZeroMem(&one, sizeof(one));
        QueryCandidate(&one, c->c[i], 1, NULL);
        AppendBio(tmp, c->c[i], one.desc);
        if (tmp->birthday[0] == 0) WcsCpy(tmp->birthday, one.birthday);
        if (tmp->birthplace[0] == 0) WcsCpy(tmp->birthplace, one.birthplace);
        if (tmp->constellation[0] == 0) WcsCpy(tmp->constellation, one.constellation);
        if (tmp->country[0] == 0) WcsCpy(tmp->country, one.country);
        if (tmp->alias[0] == 0) WcsCpy(tmp->alias, one.alias);
        if (tmp->similar[0] == 0) WcsCpy(tmp->similar, one.similar);
    }
}

static DWORD WINAPI WikiThread(void *param)
{
    WikiJob *job = (WikiJob *)param;
    WikiInfo *w = job->w;
    WikiInfo tmp;
    WikiCands c;
    int ok, wholeHit;

    ZeroMem(&tmp, sizeof(tmp));
    WcsCpy(tmp.artist, job->artist);
    NameCands(job->artist, &c);

    wholeHit = QueryWholeNames(&tmp, &c);
    /* 酷我确认是真实艺人/组合（如「小娟 & 山谷里的居民」）就不拆成两个人；
       只有空壳条目（如合作单曲拼名）才按合作歌手逐位查询。 */
    if (tmp.desc[0] == 0 && !wholeHit)
        QuerySplitMembers(&tmp, &c);

    ok = (tmp.desc[0] != 0 || tmp.birthday[0] != 0 || tmp.birthplace[0] != 0);

    /* 只有代号仍匹配才写回，避免旧请求覆盖新曲目的资料 */
    if (job->gen == w->gen)
    {
        WcsCpy(w->artist, tmp.artist);
        WcsCpy(w->desc, tmp.desc);
        WcsCpy(w->birthday, tmp.birthday);
        WcsCpy(w->birthplace, tmp.birthplace);
        WcsCpy(w->constellation, tmp.constellation);
        WcsCpy(w->country, tmp.country);
        WcsCpy(w->alias, tmp.alias);
        WcsCpy(w->similar, tmp.similar);
        InterlockedExchange(&w->state, ok ? WIKI_READY : WIKI_FAIL);
    }
    MemFree(job);
    return 0;
}

void Wiki_Init(WikiInfo *w)
{
    ZeroMem(w, sizeof(WikiInfo));
    w->state = WIKI_IDLE;
}

void Wiki_Done(WikiInfo *w)
{
    Wiki_Cancel(w);
}

void Wiki_Cancel(WikiInfo *w)
{
    /* 只作废结果，不等网络线程：切歌时界面不卡顿。线程自己释放 job。 */
    InterlockedIncrement(&w->gen);
    if (w->hThread != NULL)
    {
        CloseHandle(w->hThread);
        w->hThread = NULL;
    }
    InterlockedExchange(&w->state, WIKI_IDLE);
}

BOOL Wiki_Query(WikiInfo *w, const WCHAR *artist)
{
    WikiJob *job;
    if (artist == NULL || artist[0] == 0) return FALSE;
    Wiki_Cancel(w);
    WcsCpy(w->artist, artist);
    ZeroMem(w->desc, sizeof(w->desc));
    ZeroMem(w->birthday, sizeof(w->birthday));
    ZeroMem(w->birthplace, sizeof(w->birthplace));
    ZeroMem(w->constellation, sizeof(w->constellation));
    ZeroMem(w->country, sizeof(w->country));
    ZeroMem(w->alias, sizeof(w->alias));
    ZeroMem(w->similar, sizeof(w->similar));

    job = (WikiJob *)MemAlloc(sizeof(WikiJob));
    if (job == NULL)
    {
        InterlockedExchange(&w->state, WIKI_FAIL);
        return FALSE;
    }
    ZeroMem(job, sizeof(WikiJob));
    job->w = w;
    job->gen = w->gen;
    WcsCpy(job->artist, artist);
    w->startTick = GetTickCount();
    InterlockedExchange(&w->state, WIKI_LOADING);
    w->hThread = CreateThread(NULL, 0, WikiThread, job, 0, NULL);
    if (w->hThread == NULL)
    {
        MemFree(job);
        InterlockedExchange(&w->state, WIKI_FAIL);
        return FALSE;
    }
    return TRUE;
}

int Wiki_Poll(WikiInfo *w)
{
    /* 网络代理卡顿等情况下单个请求可能拖很久，超时就结束等待并作废线程结果，
       避免界面一直停在「正在查询歌手资料…」。 */
    if (w->state == WIKI_LOADING &&
        (int)(GetTickCount() - w->startTick) > WIKI_TIMEOUT_MS)
    {
        if (InterlockedCompareExchange(&w->state, WIKI_FAIL, WIKI_LOADING) == WIKI_LOADING)
            InterlockedIncrement(&w->gen);
    }
    return (int)w->state;
}

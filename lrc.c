/* LRC 歌词解析。 */
#include "lrc.h"

/* 无 BOM 时判断字节流是否为合法 UTF-8：多字节序列必须完整合法，
   排除孤立续字节、过长编码与代理区。合法则按 UTF-8 解码，否则回退 CP_ACP。 */
static int LooksLikeUtf8(const unsigned char *b, int len)
{
    int i = 0, multi = 0;
    while (i < len)
    {
        unsigned char c = b[i];
        if (c < 0x80) { i++; continue; }
        if (c >= 0xC2 && c <= 0xDF)
        {
            if (i + 1 >= len || (b[i + 1] & 0xC0) != 0x80) return 0;
            multi = 1; i += 2; continue;
        }
        if (c >= 0xE0 && c <= 0xEF)
        {
            if (i + 2 >= len) return 0;
            if ((b[i + 1] & 0xC0) != 0x80 || (b[i + 2] & 0xC0) != 0x80) return 0;
            if (c == 0xE0 && b[i + 1] < 0xA0) return 0;
            if (c == 0xED && b[i + 1] >= 0xA0) return 0;
            multi = 1; i += 3; continue;
        }
        if (c >= 0xF0 && c <= 0xF4)
        {
            if (i + 3 >= len) return 0;
            if ((b[i + 1] & 0xC0) != 0x80 || (b[i + 2] & 0xC0) != 0x80 ||
                (b[i + 3] & 0xC0) != 0x80) return 0;
            if (c == 0xF0 && b[i + 1] < 0x90) return 0;
            if (c == 0xF4 && b[i + 1] > 0x8F) return 0;
            multi = 1; i += 4; continue;
        }
        return 0;
    }
    return multi;
}

static BOOL DecodeFile(const WCHAR *path, WCHAR **out, int *outLen)
{
    void *raw = NULL;
    int len = 0, off = 0, wide = 0, i;
    UINT cp = CP_ACP;
    unsigned char *b;
    WCHAR *text;

    if (!ReadWholeFile(path, &raw, &len) || raw == NULL) return FALSE;
    b = (unsigned char *)raw;
    if (len >= 2 && b[0] == 0xFF && b[1] == 0xFE)
    {
        wide = 1;
        off = 2;
    }
    else if (len >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF)
    {
        cp = CP_UTF8;
        off = 3;
    }
    else if (LooksLikeUtf8(b, len))
    {
        cp = CP_UTF8;     /* UTF-8 无 BOM */
        off = 0;
    }

    if (wide)
    {
        int n = (len - off) / 2;
        text = (WCHAR *)MemAlloc((n + 2) * (int)sizeof(WCHAR));
        if (text == NULL) { MemFree(raw); return FALSE; }
        for (i = 0; i < n; i++)
            text[i] = (WCHAR)(b[off + i * 2] | (b[off + i * 2 + 1] << 8));
        text[n] = 0;
        *outLen = n;
    }
    else
    {
        int cap = len - off + 2;
        text = (WCHAR *)MemAlloc(cap * 2 * (int)sizeof(WCHAR));
        if (text == NULL) { MemFree(raw); return FALSE; }
        MultiToWide(cp, (const char *)(b + off), text, cap * 2);
        *outLen = WcsLen(text);
    }
    MemFree(raw);
    *out = text;
    return TRUE;
}

static BOOL ParseTag(const WCHAR *p, int *msOut, int *usedOut)
{
    const WCHAR *start = p;
    int min = 0, sec = 0, frac = 0, digits = 0;
    if (*p != L'[') return FALSE;
    p++;
    while (*p >= L'0' && *p <= L'9')
    {
        min = min * 10 + (*p - L'0');
        p++;
    }
    if (*p != L':') return FALSE;
    p++;
    while (*p >= L'0' && *p <= L'9')
    {
        sec = sec * 10 + (*p - L'0');
        p++;
    }
    if (*p == L'.' || *p == L':')
    {
        p++;
        while (*p >= L'0' && *p <= L'9')
        {
            if (digits < 3) frac = frac * 10 + (*p - L'0');
            digits++;
            p++;
        }
    }
    if (digits == 1) frac *= 100;
    else if (digits == 2) frac *= 10;
    while (*p != 0 && *p != L']') p++;
    if (*p != L']') return FALSE;
    p++;
    *msOut = (min * 60 + sec) * 1000 + frac;
    *usedOut = (int)(p - start);
    return TRUE;
}

/* 带时间戳的元信息行不是歌词正文，跳过。 */
static int IsMetaLine(const WCHAR *text, int len)
{
    static const WCHAR *keys[] =
    {
        L"词：", L"词:", L"曲：", L"曲:", L"作词", L"作曲", L"编曲",
        L"演唱", L"歌手", L"歌手：", L"演唱：", L"制作", L"歌词：",
        L"lt:", L"t-time:", L"by:", L"offset:", NULL
    };
    WCHAR first[64];
    int n = len, i, k;
    if (n <= 0) return 1;
    if (n > 63) n = 63;
    for (i = 0; i < n; i++) first[i] = text[i];
    first[n] = 0;
    for (k = 0; keys[k] != NULL; k++)
    {
        int kl = 0;
        while (keys[k][kl] != 0) kl++;
        for (i = 0; i + kl <= n; i++)
        {
            int ok = 1, j;
            for (j = 0; j < kl; j++)
            {
                WCHAR a = first[i + j], b = keys[k][j];
                if (a >= L'A' && a <= L'Z') a = (WCHAR)(a - L'A' + L'a');
                if (b >= L'A' && b <= L'Z') b = (WCHAR)(b - L'A' + L'a');
                if (a != b) { ok = 0; break; }
            }
            if (ok) return 1;
        }
    }
    return 0;
}

static void AddLine(Lrc *l, int ms, const WCHAR *text, int len)
{
    WCHAR *copy;
    int i;
    if (l->count >= LRC_MAX_LINES || len <= 0) return;
    if (IsMetaLine(text, len)) return;
    copy = (WCHAR *)MemAlloc((len + 1) * (int)sizeof(WCHAR));
    if (copy == NULL) return;
    for (i = 0; i < len; i++) copy[i] = text[i];
    copy[len] = 0;
    l->times[l->count] = ms;
    l->lines[l->count] = copy;
    l->count++;
}

void LrcInit(Lrc *l)
{
    ZeroMem(l, sizeof(Lrc));
    l->times = (int *)MemAlloc(LRC_MAX_LINES * (int)sizeof(int));
    l->lines = (WCHAR **)MemAlloc(LRC_MAX_LINES * (int)sizeof(WCHAR *));
    if (l->times == NULL || l->lines == NULL)
    {
        /* 部分分配失败：不能留下半初始化状态，否则 LrcDone 会误判 */
        MemFree(l->times);
        MemFree(l->lines);
        l->times = NULL;
        l->lines = NULL;
    }
}

void LrcDone(Lrc *l)
{
    int i;
    if (l->lines != NULL)
        for (i = 0; i < l->count; i++) MemFree(l->lines[i]);
    MemFree(l->lines);
    MemFree(l->times);
    ZeroMem(l, sizeof(Lrc));
}

/* 取下一非空行：更新 *pos 到下一行起点，返回行范围 [start,end)。 */
static int NextLine(const WCHAR *text, int *pos, int *start, int *end)
{
    while (text[*pos] == L'\r' || text[*pos] == L'\n') (*pos)++;
    if (text[*pos] == 0) return 0;
    *start = *pos;
    while (text[*pos] != 0 && text[*pos] != L'\r' && text[*pos] != L'\n') (*pos)++;
    *end = *pos;
    return 1;
}

BOOL LrcLoad(Lrc *l, const WCHAR *path)
{
    WCHAR *text = NULL;
    int textLen = 0, pos = 0;
    int i, j;

    LrcDone(l);
    LrcInit(l);
    if (!DecodeFile(path, &text, &textLen) || text == NULL) return FALSE;

    while (NextLine(text, &pos, &i, &j))
    {
        int p = i, ms, used;
        while (p < j)
        {
            if (text[p] == L'[' && ParseTag(text + p, &ms, &used))
            {
                int start = p + used, end = start;
                while (end < j && text[end] != L'[') end++;
                AddLine(l, ms, text + start, end - start);
                l->timed = 1;   /* 至少有一个真实时间戳 */
                p = end;
            }
            else p++;
        }
    }

    /* 无时间戳文本解析后为 0 行时，把每个非空正文行按均匀间隔
       (PLAIN_LRC_STEP_MS) 排上伪时间戳，让歌词能显示并顺序推进。
       元信息行由 AddLine 内的 IsMetaLine 统一过滤。 */
    if (l->count == 0)
    {
        int pseudo = 0;
        pos = 0;
        while (NextLine(text, &pos, &i, &j))
        {
            int start = i;
            while (start < j && (text[start] == L' ' || text[start] == L'\t')) start++;
            if (start < j)
            {
                int before = l->count;
                AddLine(l, pseudo, text + start, j - start);
                if (l->count > before) pseudo += PLAIN_LRC_STEP_MS;
            }
        }
    }
    MemFree(text);

    for (i = 1; i < l->count; i++)
    {
        int t = l->times[i];
        WCHAR *s = l->lines[i];
        j = i - 1;
        while (j >= 0 && l->times[j] > t)
        {
            l->times[j + 1] = l->times[j];
            l->lines[j + 1] = l->lines[j];
            j--;
        }
        l->times[j + 1] = t;
        l->lines[j + 1] = s;
    }
    return l->count > 0;
}

int LrcIndexAt(Lrc *l, int ms)
{
    int i, best = 0;
    if (l->count <= 0) return -1;
    best = 0;
    for (i = 0; i < l->count; i++)
    {
        if (l->times[i] <= ms) best = i;
        else break;
    }
    return best;
}

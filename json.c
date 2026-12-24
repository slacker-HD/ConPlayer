/* 只读 JSON 切片解析。 */
#include "json.h"

typedef struct
{
    const char *s;
    int len;
    int pos;
} JC;

static int JIsWs(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static void JTrim(JVal *v)
{
    while (v->len > 0 && JIsWs(v->s[0])) { v->s++; v->len--; }
    while (v->len > 0 && JIsWs(v->s[v->len - 1])) v->len--;
}

void JValMake(JVal *v, const char *s, int len)
{
    v->s = s;
    v->len = len;
    JTrim(v);
}

static void JcSkipWs(JC *j)
{
    while (j->pos < j->len && JIsWs(j->s[j->pos])) j->pos++;
}

static int JcParseString(JC *j, const char **out, int *outLen);

static void JcSkipValue(JC *j, int depth)
{
    char c, close;
    if (depth > 64) return;
    JcSkipWs(j);
    if (j->pos >= j->len) return;
    c = j->s[j->pos];
    if (c == '"')
    {
        const char *sk;
        int skLen;
        JcParseString(j, &sk, &skLen);
        return;
    }
    if (c != '{' && c != '[')
    {
        while (j->pos < j->len)
        {
            char d = j->s[j->pos];
            if (JIsWs(d) || d == ',' || d == '}' || d == ']') break;
            j->pos++;
        }
        return;
    }

    close = (c == '{') ? '}' : ']';
    j->pos++;
    for (;;)
    {
        JcSkipWs(j);
        if (j->pos >= j->len) return;
        if (j->s[j->pos] == close) { j->pos++; return; }
        if (j->s[j->pos] == ',') { j->pos++; continue; }
        if (c == '{')
        {
            const char *key;
            int keyLen;
            if (!JcParseString(j, &key, &keyLen)) { j->pos++; continue; }
            (void)key;
            (void)keyLen;
            JcSkipWs(j);
            if (j->pos < j->len && j->s[j->pos] == ':') j->pos++;
            JcSkipValue(j, depth + 1);
        }
        else
        {
            JcSkipValue(j, depth + 1);
        }
    }
}

static int JcParseString(JC *j, const char **out, int *outLen)
{
    int start;
    JcSkipWs(j);
    if (j->pos >= j->len || j->s[j->pos] != '"') return 0;
    j->pos++;
    start = j->pos;
    while (j->pos < j->len)
    {
        char c = j->s[j->pos++];
        if (c == '\\')
        {
            if (j->pos >= j->len) return 0;
            j->pos++;
        }
        else if (c == '"')
        {
            *out = j->s + start;
            *outLen = j->pos - 1 - start;
            return 1;
        }
    }
    return 0;
}

BOOL JObjectFind(JVal obj, const char *key, JVal *out)
{
    JC j;
    JTrim(&obj);
    if (obj.len < 2 || obj.s[0] != '{') return FALSE;
    j.s = obj.s;
    j.len = obj.len;
    j.pos = 1;
    for (;;)
    {
        const char *k;
        int klen, start;
        JcSkipWs(&j);
        if (j.pos >= j.len) return FALSE;
        if (j.s[j.pos] == '}') { j.pos++; return FALSE; }
        if (j.s[j.pos] == ',') { j.pos++; continue; }
        if (!JcParseString(&j, &k, &klen)) return FALSE;
        JcSkipWs(&j);
        if (j.pos >= j.len || j.s[j.pos] != ':') return FALSE;
        j.pos++;
        JcSkipWs(&j);
        start = j.pos;
        JcSkipValue(&j, 0);
        out->s = j.s + start;
        out->len = j.pos - start;
        JTrim(out);
        if (klen == AStrLen(key) && AStrEqN(k, key, klen)) return TRUE;
    }
}

BOOL JArrayNext(JVal arr, int *cursor, JVal *out)
{
    JC j;
    JTrim(&arr);
    if (arr.len < 2 || arr.s[0] != '[') return FALSE;
    if (*cursor <= 0) *cursor = 1;
    if (*cursor >= arr.len) return FALSE;
    j.s = arr.s;
    j.len = arr.len;
    j.pos = *cursor;
    for (;;)
    {
        int start;
        JcSkipWs(&j);
        if (j.pos >= j.len || j.s[j.pos] == ']') return FALSE;
        if (j.s[j.pos] == ',') { j.pos++; continue; }
        start = j.pos;
        JcSkipValue(&j, 0);
        out->s = j.s + start;
        out->len = j.pos - start;
        JTrim(out);
        *cursor = j.pos;
        return TRUE;
    }
}

static int HexVal(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

static int Hex4(const char *s)
{
    return (HexVal(s[0]) << 12) | (HexVal(s[1]) << 8) |
           (HexVal(s[2]) << 4) | HexVal(s[3]);
}

static void Utf8Append(char *out, int *pos, unsigned long cp)
{
    if (cp > 0x10FFFF) cp = 0xFFFD;
    if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;
    if (cp < 0x80)
    {
        out[(*pos)++] = (char)cp;
        return;
    }
    if (cp < 0x800)
    {
        out[(*pos)++] = (char)(0xC0 | (cp >> 6));
        out[(*pos)++] = (char)(0x80 | (cp & 0x3F));
        return;
    }
    if (cp < 0x10000)
    {
        out[(*pos)++] = (char)(0xE0 | (cp >> 12));
        out[(*pos)++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[(*pos)++] = (char)(0x80 | (cp & 0x3F));
        return;
    }
    out[(*pos)++] = (char)(0xF0 | (cp >> 18));
    out[(*pos)++] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[(*pos)++] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[(*pos)++] = (char)(0x80 | (cp & 0x3F));
}

char *JStringUtf8(JVal v)
{
    char *out;
    int i = 1, o = 0;
    JTrim(&v);
    if (v.len < 2 || v.s[0] != '"') return NULL;
    out = (char *)MemAlloc(v.len + 1);
    if (out == NULL) return NULL;

    while (i < v.len)
    {
        unsigned char c = (unsigned char)v.s[i];
        if (c == '"') break;
        if (c != '\\')
        {
            out[o++] = (char)c;
            i++;
            continue;
        }
        i++;
        if (i >= v.len) break;
        c = (unsigned char)v.s[i++];
        switch (c)
        {
        case '"':  out[o++] = '"';  break;
        case '\\': out[o++] = '\\'; break;
        case '/':  out[o++] = '/';  break;
        case 'b':  out[o++] = '\b'; break;
        case 'f':  out[o++] = '\f'; break;
        case 'n':  out[o++] = '\n'; break;
        case 'r':  out[o++] = '\r'; break;
        case 't':  out[o++] = '\t'; break;
        case 'u':
            if (i + 4 <= v.len)
            {
                unsigned long cp = (unsigned long)Hex4(v.s + i);
                i += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF &&
                    i + 6 <= v.len && v.s[i] == '\\' && v.s[i + 1] == 'u')
                {
                    unsigned long lo = (unsigned long)Hex4(v.s + i + 2);
                    if (lo >= 0xDC00 && lo <= 0xDFFF)
                    {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        i += 6;
                    }
                }
                Utf8Append(out, &o, cp);
            }
            break;
        default:
            out[o++] = (char)c;
            break;
        }
    }
    out[o] = 0;
    return out;
}

/* JSON 字符串转 WCHAR；目标缓冲不足时按 UTF-8 字符边界安全截断，
   避免长简介（酷我 desc 可达数十 KB）因缓冲不足整段丢失。 */
BOOL JStringW(JVal v, WCHAR *dst, int dstLen)
{
    char *u = JStringUtf8(v);
    BOOL ok;
    if (u == NULL || dstLen <= 0) { dst[0] = 0; return FALSE; }
    ok = MultiToWide(CP_UTF8, u, dst, dstLen);
    if (!ok)
    {
        int i, n = 0, uLen = AStrLen(u);
        for (i = 0; i < uLen && n < dstLen - 1; )
        {
            unsigned char c = (unsigned char)u[i];
            int bytes = (c < 0x80) ? 1 : ((c & 0xE0) == 0xC0) ? 2 :
                        ((c & 0xF0) == 0xE0) ? 3 : 4;
            WCHAR wch = 0;
            if (i + bytes > uLen ||
                MultiByteToWideChar(CP_UTF8, 0, u + i, bytes, &wch, 1) == 0) break;
            dst[n++] = wch;
            i += bytes;
        }
        dst[n] = 0;
        ok = TRUE;
    }
    MemFree(u);
    WcsTrim(dst);
    return ok;
}

DWORDLONG JNumberUInt(JVal v)
{
    DWORDLONG n = 0;
    int i = 0;
    JTrim(&v);
    if (v.s[0] == '-' || v.s[0] == '+') i++;
    while (i < v.len && v.s[i] >= '0' && v.s[i] <= '9')
    {
        n = n * 10 + (DWORDLONG)(v.s[i] - '0');
        i++;
    }
    return n;
}

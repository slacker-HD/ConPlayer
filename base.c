/* 基础工具：字符串、内存、时间与路径。 */
#include "base.h"

int WcsLen(const WCHAR *s)
{
    int n = 0;
    while (s[n] != 0) n++;
    return n;
}

int AStrLen(const char *s)
{
    int n = 0;
    while (s != NULL && s[n] != 0) n++;
    return n;
}

int AStrEqN(const char *a, const char *b, int n)
{
    int i;
    for (i = 0; i < n; i++)
    {
        if (a[i] != b[i] || a[i] == 0) return 0;
    }
    return 1;
}

void AStrCpy(char *dst, int dstLen, const char *src)
{
    int i = 0;
    if (dstLen <= 0) return;
    while (src != NULL && src[i] != 0 && i < dstLen - 1)
    {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

void AStrCat(char *dst, int dstLen, const char *src)
{
    int n = AStrLen(dst);
    if (n >= dstLen - 1) return;
    AStrCpy(dst + n, dstLen - n, src);
}

void WcsCpy(WCHAR *d, const WCHAR *s)
{
    while (*s != 0) *d++ = *s++;
    *d = 0;
}

void WcsCat(WCHAR *d, const WCHAR *s)
{
    while (*d != 0) d++;
    WcsCpy(d, s);
}

void WcsCatCh(WCHAR *d, WCHAR ch)
{
    while (*d != 0) d++;
    *d++ = ch;
    *d = 0;
}

int WcsCmpI(const WCHAR *a, const WCHAR *b)
{
    int r = CompareStringW(LOCALE_USER_DEFAULT, NORM_IGNORECASE, a, -1, b, -1);
    if (r == CSTR_EQUAL) return 0;
    return (r == CSTR_LESS_THAN) ? -1 : 1;
}

WCHAR WLowerAscii(WCHAR c)
{
    if (c >= L'A' && c <= L'Z') return (WCHAR)(c - L'A' + L'a');
    return c;
}

int WcsContainI(const WCHAR *s, const WCHAR *sub)
{
    int n = WcsLen(sub), hn = WcsLen(s), i, j;
    if (n <= 0) return 1;
    if (hn < n) return 0;
    for (i = 0; i + n <= hn; i++)
    {
        for (j = 0; j < n; j++)
            if (WLowerAscii(s[i + j]) != WLowerAscii(sub[j])) break;
        if (j == n) return 1;
    }
    return 0;
}

void WcsTrim(WCHAR *s)
{
    int n = WcsLen(s), start = 0, end = n;
    while (start < end && (s[start] == L' ' || s[start] == L'\t')) start++;
    while (end > start && (s[end - 1] == L' ' || s[end - 1] == L'\t')) end--;
    if (start > 0)
    {
        int i = 0;
        while (i < end - start) { s[i] = s[start + i]; i++; }
    }
    s[end - start] = 0;
}

int DirExists(const WCHAR *path)
{
    DWORD attr;
    if (path == NULL || path[0] == 0) return 0;
    attr = GetFileAttributesW(path);
    if (attr == INVALID_FILE_ATTRIBUTES) return 0;
    return (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

void IntToW(int v, WCHAR *out)
{
    WCHAR tmp[16];
    int n = 0, neg = 0;
    if (v < 0) { neg = 1; v = -v; }
    if (v == 0) tmp[n++] = L'0';
    while (v > 0)
    {
        tmp[n++] = (WCHAR)(L'0' + (v % 10));
        v /= 10;
    }
    if (neg) *out++ = L'-';
    while (n > 0) *out++ = tmp[--n];
    *out = 0;
}

void IntToW2(int v, WCHAR *out)
{
    if (v < 0) v = 0;
    if (v > 99) v = 99;
    out[0] = (WCHAR)(L'0' + v / 10);
    out[1] = (WCHAR)(L'0' + v % 10);
    out[2] = 0;
}

int AtoiW(const WCHAR *s)
{
    int v = 0, neg = 0;
    while (*s == L' ' || *s == L'\t') s++;
    if (*s == L'-') { neg = 1; s++; }
    else if (*s == L'+') s++;
    while (*s >= L'0' && *s <= L'9')
    {
        v = v * 10 + (*s - L'0');
        s++;
    }
    return neg ? -v : v;
}

void ZeroMem(void *p, int n)
{
    volatile unsigned char *b = (volatile unsigned char *)p;
    int i;
    for (i = 0; i < n; i++) b[i] = 0;
}

void *memcpy(void *dst, const void *src, size_t n)
{
    volatile unsigned char *d = (volatile unsigned char *)dst;
    const volatile unsigned char *s = (const volatile unsigned char *)src;
    size_t i;
    for (i = 0; i < n; i++) d[i] = s[i];
    return dst;
}

void *MemAlloc(int bytes)
{
    if (bytes <= 0) return NULL;
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)bytes);
}

void *MemRealloc(void *p, int bytes)
{
    if (bytes <= 0) return NULL;
    /* HeapReAlloc 要求指针来自 HeapAlloc；NULL 必须走分配而非重分配 */
    if (p == NULL)
        return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)bytes);
    return HeapReAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, p, (SIZE_T)bytes);
}

void MemFree(void *p)
{
    if (p != NULL) HeapFree(GetProcessHeap(), 0, p);
}

int MultiToWide(UINT cp, const char *src, WCHAR *dst, int dstLen)
{
    int n = MultiByteToWideChar(cp, 0, src, -1, dst, dstLen);
    return n > 0 ? n : 0;
}

int WideToMulti(UINT cp, const WCHAR *src, char *dst, int dstLen)
{
    int n = WideCharToMultiByte(cp, 0, src, -1, dst, dstLen, NULL, NULL);
    return n > 0 ? n : 0;
}

BOOL ReadWholeFile(const WCHAR *path, void **out, int *outLen)
{
    HANDLE h;
    DWORD size, got;
    unsigned char *buf;

    if (out != NULL) *out = NULL;
    if (outLen != NULL) *outLen = 0;
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    size = GetFileSize(h, NULL);
    if (size == INVALID_FILE_SIZE || size > 64 * 1024 * 1024)
    {
        CloseHandle(h);
        return FALSE;
    }
    buf = (unsigned char *)MemAlloc((int)size + 2);
    if (buf == NULL)
    {
        CloseHandle(h);
        return FALSE;
    }
    got = 0;
    if (size > 0 && !ReadFile(h, buf, size, &got, NULL))
    {
        MemFree(buf);
        CloseHandle(h);
        return FALSE;
    }
    CloseHandle(h);
    buf[got] = 0;
    buf[got + 1] = 0;
    if (out != NULL) *out = buf;
    if (outLen != NULL) *outLen = (int)got;
    return TRUE;
}

BOOL WriteWholeFile(const WCHAR *path, const void *data, int len)
{
    HANDLE h;
    DWORD written = 0;
    h = CreateFileW(path, GENERIC_WRITE, 0, NULL,
                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    if (len > 0 && !WriteFile(h, data, (DWORD)len, &written, NULL))
    {
        CloseHandle(h);
        return FALSE;
    }
    CloseHandle(h);
    return TRUE;
}

int PathDir(const WCHAR *path, WCHAR *out, int outLen)
{
    int n = 0, i;
    const WCHAR *p;
    if (outLen <= 0) return 0;
    for (p = path; *p != 0; p++)
    {
        if (*p == L'\\' || *p == L'/') n = (int)(p - path) + 1;
    }
    if (n > outLen - 1) n = outLen - 1;
    for (i = 0; i < n; i++) out[i] = path[i];
    out[n] = 0;
    return n;
}

int PathName(const WCHAR *path, WCHAR *out, int outLen)
{
    int start = 0, i, n;
    const WCHAR *p;
    if (outLen <= 0) return 0;
    for (p = path; *p != 0; p++)
    {
        if (*p == L'\\' || *p == L'/') start = (int)(p - path) + 1;
    }
    n = WcsLen(path + start);
    if (n > outLen - 1) n = outLen - 1;
    for (i = 0; i < n; i++) out[i] = path[start + i];
    out[n] = 0;
    return n;
}

void PathJoin(WCHAR *out, int outLen, const WCHAR *dir, const WCHAR *name)
{
    WcsCpy(out, dir);
    if (outLen > 0 && out[WcsLen(out) - 1] != L'\\' &&
        out[WcsLen(out) - 1] != L'/')
        WcsCatCh(out, L'\\');
    WcsCat(out, name);
}

void ExeDirPath(WCHAR *out)
{
    WCHAR exe[MAX_PATH];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    PathDir(exe, out, MAX_PATH);
}

void ExeFilePath(WCHAR *out, const WCHAR *name)
{
    WCHAR dir[MAX_PATH];
    ExeDirPath(dir);
    PathJoin(out, MAX_PATH, dir, name);
}

void LrcNameFor(const WCHAR *file, WCHAR *name)
{
    int i, dot = -1, n;
    PathName(file, name, MAX_PATH);
    for (i = 0; name[i] != 0; i++) if (name[i] == L'.') dot = i;
    if (dot > 0) name[dot] = 0;
    n = WcsLen(name);
    if (n > MAX_PATH - 6) n = MAX_PATH - 6;
    name[n] = 0;
    WcsCat(name, L".lrc");
}

/* HTTP GET：动态加载 winhttp.dll。 */
#include "http.h"

#define HTTP_QUERY_STATUS_CODE   19
#define HTTP_QUERY_FLAG_NUMBER   0x20000000
#define HTTP_ACCESS_DEFAULT      0
#define HTTP_ACCESS_NAMED_PROXY  3
#define HTTP_FLAG_SECURE         0x00800000
#define HTTP_MAX_RESPONSE        (2 * 1024 * 1024)

typedef void *HD;

typedef HD (WINAPI *FN_HttpOpen)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD);
typedef HD (WINAPI *FN_HttpConnect)(HD, LPCWSTR, unsigned short, DWORD);
typedef HD (WINAPI *FN_HttpOpenRequest)(HD, LPCWSTR, LPCWSTR, LPCWSTR,
                                        LPCWSTR, LPCWSTR *, DWORD);
typedef BOOL (WINAPI *FN_HttpSendRequest)(HD, LPCWSTR, DWORD, LPVOID,
                                          DWORD, DWORD, DWORD_PTR);
typedef BOOL (WINAPI *FN_HttpReceiveResponse)(HD, LPVOID);
typedef BOOL (WINAPI *FN_HttpQueryHeaders)(HD, DWORD, LPCWSTR, LPVOID,
                                           LPDWORD, LPDWORD);
typedef BOOL (WINAPI *FN_HttpReadData)(HD, LPVOID, DWORD, LPDWORD);
typedef BOOL (WINAPI *FN_HttpSetTimeouts)(HD, int, int, int, int);
typedef BOOL (WINAPI *FN_HttpCloseHandle)(HD);

typedef struct
{
    int loaded;
    HMODULE hMod;
    FN_HttpOpen Open;
    FN_HttpConnect Connect;
    FN_HttpOpenRequest OpenRequest;
    FN_HttpSendRequest SendRequest;
    FN_HttpReceiveResponse ReceiveResponse;
    FN_HttpQueryHeaders QueryHeaders;
    FN_HttpReadData ReadData;
    FN_HttpSetTimeouts SetTimeouts;
    FN_HttpCloseHandle CloseHandle;
} HttpApi;

static HttpApi s_http;
static volatile LONG s_httpInitLock;   /* 歌词下载与百科查询可能并发，初始化只做一次 */

static int PrefixEqI(const WCHAR *s, const WCHAR *prefix, int n)
{
    int i;
    for (i = 0; i < n; i++)
    {
        if (WLowerAscii(s[i]) != WLowerAscii(prefix[i])) return 0;
    }
    return 1;
}

static BOOL GetProxySetting(WCHAR *host, int hostLen, unsigned short *port)
{
    WCHAR val[512];
    DWORD n;
    int i, colon = 0;
    WCHAR *p = val;

    n = GetEnvironmentVariableW(L"HTTP_PROXY", val, 512);
    if (n == 0 || n >= 512)
        n = GetEnvironmentVariableW(L"http_proxy", val, 512);
    if (n == 0 || n >= 512) return FALSE;

    if (PrefixEqI(p, L"http://", 7)) p += 7;
    else if (PrefixEqI(p, L"https://", 8)) p += 8;
    for (i = 0; p[i] != 0; i++)
    {
        if (p[i] == L':') { colon = i; break; }
    }
    if (colon > 0)
    {
        *port = (unsigned short)AtoiW(p + colon + 1);
        p[colon] = 0;
    }
    else
    {
        *port = 80;
    }
    while (p[0] != 0 && (p[WcsLen(p) - 1] == L'/' ||
                         p[WcsLen(p) - 1] == L' ')) p[WcsLen(p) - 1] = 0;
    if (p[0] == 0 || *port == 0) return FALSE;
    for (i = 0; p[i] != 0 && i < hostLen - 1; i++) host[i] = p[i];
    host[i] = 0;
    return TRUE;
}

static BOOL HttpInit(void)
{
    if (s_http.loaded) return s_http.Open != NULL;
    if (InterlockedCompareExchange(&s_httpInitLock, 1, 0) != 0)
    {
        while (!s_http.loaded) Sleep(1);
        return s_http.Open != NULL;
    }
    ZeroMem(&s_http, sizeof(HttpApi));
    s_http.hMod = LoadLibraryW(L"winhttp.dll");
    if (s_http.hMod == NULL) { s_http.loaded = 1; return FALSE; }

    s_http.Open = (FN_HttpOpen)(ULONG_PTR)GetProcAddress(s_http.hMod, "WinHttpOpen");
    s_http.Connect = (FN_HttpConnect)(ULONG_PTR)GetProcAddress(s_http.hMod, "WinHttpConnect");
    s_http.OpenRequest = (FN_HttpOpenRequest)(ULONG_PTR)GetProcAddress(s_http.hMod, "WinHttpOpenRequest");
    s_http.SendRequest = (FN_HttpSendRequest)(ULONG_PTR)GetProcAddress(s_http.hMod, "WinHttpSendRequest");
    s_http.ReceiveResponse = (FN_HttpReceiveResponse)(ULONG_PTR)GetProcAddress(s_http.hMod, "WinHttpReceiveResponse");
    s_http.QueryHeaders = (FN_HttpQueryHeaders)(ULONG_PTR)GetProcAddress(s_http.hMod, "WinHttpQueryHeaders");
    s_http.ReadData = (FN_HttpReadData)(ULONG_PTR)GetProcAddress(s_http.hMod, "WinHttpReadData");
    s_http.SetTimeouts = (FN_HttpSetTimeouts)(ULONG_PTR)GetProcAddress(s_http.hMod, "WinHttpSetTimeouts");
    s_http.CloseHandle = (FN_HttpCloseHandle)(ULONG_PTR)GetProcAddress(s_http.hMod, "WinHttpCloseHandle");

    s_http.loaded = 1;
    return s_http.Open != NULL && s_http.Connect != NULL &&
           s_http.OpenRequest != NULL && s_http.SendRequest != NULL &&
           s_http.ReceiveResponse != NULL && s_http.QueryHeaders != NULL &&
           s_http.ReadData != NULL && s_http.CloseHandle != NULL;
}

static char *GrowBuf(char *buf, int *cap)
{
    int next = *cap * 2;
    char *p;
    if (next > HTTP_MAX_RESPONSE) return NULL;
    p = (char *)MemAlloc(next);
    if (p == NULL) return NULL;
    memcpy(p, buf, *cap);
    MemFree(buf);
    *cap = next;
    return p;
}

char *HttpGet(const WCHAR *host, unsigned short port,
              const char *path, const WCHAR *userAgent,
              const WCHAR *headers, int *outLen)
{
    WCHAR pathW[2048], proxyHost[256], proxySpec[300], portW[16];
    unsigned short proxyPort = 80;
    DWORD status = 0, statusLen, idx = 0;
    HD session = NULL, connect = NULL, request = NULL;
    char *buf = NULL;
    int cap, len = 0;

    if (outLen != NULL) *outLen = 0;
    if (host == NULL || path == NULL) return NULL;
    if (!HttpInit()) return NULL;
    if (!MultiToWide(CP_ACP, path, pathW, 2048)) return NULL;

    if (GetProxySetting(proxyHost, 256, &proxyPort))
    {
        IntToW((int)proxyPort, portW);
        WcsCpy(proxySpec, proxyHost);
        WcsCatCh(proxySpec, L':');
        WcsCat(proxySpec, portW);
        session = s_http.Open(userAgent, HTTP_ACCESS_NAMED_PROXY,
                              proxySpec, NULL, 0);
    }
    else
        session = s_http.Open(userAgent, HTTP_ACCESS_DEFAULT,
                              NULL, NULL, 0);
    if (session == NULL) return NULL;
    if (s_http.SetTimeouts != NULL)
        s_http.SetTimeouts(session, 5000, 5000, 10000, 20000);

    connect = s_http.Connect(session, host, port, 0);
    if (connect == NULL) goto done;
    request = s_http.OpenRequest(connect, L"GET", pathW, NULL, NULL, NULL,
                                 port == 443 ? HTTP_FLAG_SECURE : 0);
    if (request == NULL) goto done;
    if (!s_http.SendRequest(request, headers,
                            headers != NULL ? (DWORD)-1 : 0,
                            NULL, 0, 0, 0)) goto done;
    if (!s_http.ReceiveResponse(request, NULL)) goto done;

    statusLen = sizeof(status);
    if (!s_http.QueryHeaders(request,
                             HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER,
                             NULL, &status, &statusLen, &idx)) goto done;
    if (status != 200) goto done;

    cap = 8192;
    buf = (char *)MemAlloc(cap);
    if (buf == NULL) goto done;
    for (;;)
    {
        DWORD got = 0, want;
        if (len + 4096 >= cap)
        {
            char *grown = GrowBuf(buf, &cap);
            if (grown == NULL) { MemFree(buf); buf = NULL; goto done; }
            buf = grown;
        }
        want = (DWORD)(cap - len - 1);
        if (want == 0 || !s_http.ReadData(request, buf + len, want, &got))
        {
            MemFree(buf);
            buf = NULL;
            goto done;
        }
        if (got == 0) break;
        len += (int)got;
    }
    buf[len] = 0;
    if (outLen != NULL) *outLen = len;

done:
    if (request != NULL) s_http.CloseHandle(request);
    if (connect != NULL) s_http.CloseHandle(connect);
    if (session != NULL) s_http.CloseHandle(session);
    return buf;
}

void HttpUrlEncode(const char *src, char *dst, int dstLen)
{
    static const char hex[] = "0123456789ABCDEF";
    int i, o = 0;
    if (dstLen <= 0) return;
    for (i = 0; src[i] != 0; i++)
    {
        unsigned char c = (unsigned char)src[i];
        if (o > dstLen - 4) break;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~')
        {
            dst[o++] = (char)c;
        }
        else
        {
            dst[o++] = '%';
            dst[o++] = hex[c >> 4];
            dst[o++] = hex[c & 0x0F];
        }
    }
    dst[o] = 0;
}

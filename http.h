#ifndef HTTP_H
#define HTTP_H

#include "base.h"

/* HTTP/HTTPS GET：动态加载 winhttp.dll，端口 443 自动启用 TLS。
   返回堆缓冲区（MemAlloc），调用方负责 MemFree；失败返回 NULL。 */
char *HttpGet(const WCHAR *host, unsigned short port,
              const char *path, const WCHAR *userAgent,
              const WCHAR *headers, int *outLen);

void HttpUrlEncode(const char *src, char *dst, int dstLen);

#endif

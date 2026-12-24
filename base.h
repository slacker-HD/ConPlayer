#ifndef BASE_H
#define BASE_H

#include <windows.h>
#include <stddef.h>

int  WcsLen(const WCHAR *s);
int  AStrLen(const char *s);
int  AStrEqN(const char *a, const char *b, int n); /* 最多比较 n 字节，遇 NUL 停止 */
void AStrCpy(char *dst, int dstLen, const char *src);
void AStrCat(char *dst, int dstLen, const char *src);
void WcsCpy(WCHAR *d, const WCHAR *s);
void WcsCat(WCHAR *d, const WCHAR *s);
void WcsCatCh(WCHAR *d, WCHAR ch);
int  WcsCmpI(const WCHAR *a, const WCHAR *b);
WCHAR WLowerAscii(WCHAR c);          /* 仅 ASCII A-Z 转小写，其余不变 */
int  WcsContainI(const WCHAR *s, const WCHAR *sub); /* 大小写不敏感子串查找 */
void WcsTrim(WCHAR *s);              /* 去掉首尾空格/Tab */
int  DirExists(const WCHAR *path);   /* 仅接受真实存在的目录，排除文件与空串 */
void IntToW(int v, WCHAR *out);
void IntToW2(int v, WCHAR *out);
int  AtoiW(const WCHAR *s);
void ZeroMem(void *p, int n);
void *memcpy(void *dst, const void *src, size_t n);
void *MemAlloc(int bytes);
void *MemRealloc(void *p, int bytes);
void MemFree(void *p);
int  MultiToWide(UINT cp, const char *src, WCHAR *dst, int dstLen);
int  WideToMulti(UINT cp, const WCHAR *src, char *dst, int dstLen);
BOOL ReadWholeFile(const WCHAR *path, void **out, int *outLen);
BOOL WriteWholeFile(const WCHAR *path, const void *data, int len);
int  PathDir(const WCHAR *path, WCHAR *out, int outLen);
int  PathName(const WCHAR *path, WCHAR *out, int outLen);
void PathJoin(WCHAR *out, int outLen, const WCHAR *dir, const WCHAR *name);
void ExeDirPath(WCHAR *out);            /* 当前 EXE 所在目录 */
void ExeFilePath(WCHAR *out, const WCHAR *name); /* EXE 目录下的文件路径 */
void LrcNameFor(const WCHAR *file, WCHAR *name); /* 曲目路径 -> 同名 .lrc 文件名 */

#endif

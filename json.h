#ifndef JSON_H
#define JSON_H

#include "base.h"

/* 极简 JSON 读取器：只读对象/数组/字符串/数字，不构建 DOM。
   JVal 指向原缓冲区切片，调用方保证底层文本在有效期内。 */
typedef struct
{
    const char *s;
    int len;
} JVal;

void  JValMake(JVal *v, const char *s, int len);
BOOL  JObjectFind(JVal obj, const char *key, JVal *out);
BOOL  JArrayNext(JVal arr, int *cursor, JVal *out);
char *JStringUtf8(JVal v);              /* MemAlloc，调用方 MemFree */
BOOL  JStringW(JVal v, WCHAR *dst, int dstLen);
DWORDLONG JNumberUInt(JVal v);

#endif

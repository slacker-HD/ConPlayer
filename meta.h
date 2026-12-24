#ifndef META_H
#define META_H

#include "base.h"

#define META_FIELD 128

typedef struct
{
    WCHAR title[META_FIELD];
    WCHAR artist[META_FIELD];
    WCHAR album[META_FIELD];
    WCHAR year[16];
    WCHAR genre[META_FIELD];
    WCHAR track[16];
    WCHAR comment[META_FIELD];
    WCHAR file[MAX_PATH];
    WCHAR dir[MAX_PATH];
    DWORDLONG size;
    int durationMs;
} TrackMeta;

/* 读取本地标签：MP3/APE/FLAC 按 APEv2 → ID3v2 → ID3v1 取并只填空缺字段，
   WMA/OGG/M4A 走各自容器解析；durationMs 由播放器传入，0 表示未知。 */
void Meta_Load(TrackMeta *m, const WCHAR *path, int durationMs);

#endif

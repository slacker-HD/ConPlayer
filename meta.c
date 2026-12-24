/* 本地 ID3 标签读取（v2.3/v2.4 文本帧 + v1）。 */
#include "meta.h"

#define META_BUF_MAX (1024 * 1024)

/* ID3v1 流派表（标准 80 项 + Winamp 扩展前 16 项） */
static const WCHAR *const s_genres[] = {
    L"Blues", L"Classic Rock", L"Country", L"Dance", L"Disco", L"Funk", L"Grunge", L"Hip-Hop",
    L"Jazz", L"Metal", L"New Age", L"Oldies", L"Other", L"Pop", L"R&B", L"Rap",
    L"Reggae", L"Rock", L"Techno", L"Industrial", L"Alternative", L"Ska", L"Death Metal",
    L"Pranks", L"Soundtrack", L"Euro-Techno", L"Ambient", L"Trip-Hop", L"Vocal", L"Jazz+Funk",
    L"Fusion", L"Trance", L"Classical", L"Instrumental", L"Acid", L"House", L"Game", L"Sound Clip",
    L"Gospel", L"Noise", L"AlternRock", L"Bass", L"Soul", L"Punk", L"Space", L"Meditative",
    L"Instrumental Pop", L"Instrumental Rock", L"Ethnic", L"Gothic", L"Darkwave", L"Techno-Industrial",
    L"Electronic", L"Pop-Folk", L"Eurodance", L"Dream", L"Southern Rock", L"Comedy", L"Cult",
    L"Gangsta", L"Top 40", L"Christian Rap", L"Pop/Funk", L"Jungle", L"Native American", L"Cabaret",
    L"New Wave", L"Psychadelic", L"Rave", L"Showtunes", L"Trailer", L"Lo-Fi", L"Tribal", L"Acid Punk",
    L"Acid Jazz", L"Polka", L"Retro", L"Musical", L"Rock & Roll", L"Hard Rock",
    L"Folk", L"Folk-Rock", L"National Folk", L"Swing", L"Fast Fusion", L"Bebob", L"Latin", L"Revival",
    L"Celtic", L"Bluegrass", L"Avantgarde", L"Gothic Rock", L"Progressive Rock", L"Psychedelic Rock",
    L"Symphonic Rock", L"Slow Rock", L"Big Band", L"Chorus", L"Easy Listening", L"Acoustic", L"Humour",
    L"Speech", L"Chanson", L"Opera", L"Chamber Music", L"Sonata", L"Symphony", L"Booty Bass", L"Primus",
    L"Porn Groove", L"Satire", L"Slow Jam", L"Club", L"Tango", L"Samba", L"Folklore", L"Ballad",
    L"Power Ballad", L"Rhythmic Soul", L"Freestyle", L"Duet", L"Punk Rock", L"Drum Solo", L"A Cappella",
    L"Euro-House", L"Dance Hall"
};

static int SyncSafe(const unsigned char *b)
{
    return ((int)(b[0] & 0x7f) << 21) | ((int)(b[1] & 0x7f) << 14) |
           ((int)(b[2] & 0x7f) << 7) | (int)(b[3] & 0x7f);
}

static unsigned Be32(const unsigned char *b)
{
    return ((unsigned)b[0] << 24) | ((unsigned)b[1] << 16) |
           ((unsigned)b[2] << 8) | (unsigned)b[3];
}
static unsigned Le32(const unsigned char *p);   /* 定义在下方 M4A 段 */

/* 把 UTF-8 / Latin-1 / UTF-16 帧内容转成 WCHAR。 skipping BOM when present. */
static void DecodeText(const unsigned char *src, int len, unsigned char enc,
                       WCHAR *out, int outLen)
{
    int i, n = 0;
    if (outLen <= 0) return;
    out[0] = 0;
    if (src == NULL || len <= 0) return;

    /* 帧内容不保证以 NUL 结尾，必须按帧长转换，否则会把下一帧 ID 读进字符串。 */
    if (enc == 0 || enc == 3)            /* ISO-8859-1 / UTF-8 */
    {
        int copied;
        if (len > outLen * 4) len = outLen * 4;
        copied = MultiByteToWideChar(enc == 3 ? CP_UTF8 : 28591, 0,
                                     (const char *)src, len, out, outLen - 1);
        if (copied > 0) out[copied] = 0;
        else out[0] = 0;
    }
    else if (enc == 1 || enc == 2)       /* UTF-16 with BOM / UTF-16BE */
    {
        if (len >= 2 && src[0] == 0xFF && src[1] == 0xFE) { src += 2; len -= 2; }
        else if (len >= 2 && src[0] == 0xFE && src[1] == 0xFF)
        {
            src += 2; len -= 2;
            enc = 2;
        }
        for (i = 0; i + 1 < len && n < outLen - 1; i += 2)
        {
            unsigned ch = enc == 2 ? ((unsigned)src[i] << 8) | src[i + 1]
                                   : ((unsigned)src[i + 1] << 8) | src[i];
            out[n++] = (WCHAR)ch;
        }
        out[n] = 0;
    }
    WcsTrim(out);
}

/* 帧 ID 转字段：返回 1 表示已识别 */
static int ApplyFrame(TrackMeta *m, const char *id,
                      const unsigned char *data, int size)
{
    WCHAR *dst = NULL;
    int dstLen = 0, overwrite = 0;
    unsigned char enc;

    if (size <= 0 || data == NULL) return 0;
    enc = data[0];

    if (id[0] == 'T' && id[1] == 'I' && (id[2] == 'T' || id[2] == '2'))
    { dst = m->title; dstLen = META_FIELD; }
    else if (id[0] == 'T' && id[1] == 'P' &&
             ((id[2] == 'E' && id[3] == '1') || id[2] == '1'))
    { dst = m->artist; dstLen = META_FIELD; overwrite = 1; }  /* 表演者 TPE1/TP1 优先 */
    else if (id[0] == 'T' && id[1] == 'P' &&
             ((id[2] == 'E' && id[3] == '2') || id[2] == '2'))
    { dst = m->artist; dstLen = META_FIELD; }  /* 专辑艺人 TPE2/TP2 仅兜底 */
    else if (id[0] == 'T' && id[1] == 'A' && (id[2] == 'L' || id[2] == 'B'))
    { dst = m->album; dstLen = META_FIELD; }
    else if ((id[0] == 'T' && id[1] == 'Y' && (id[2] == 'E' || id[2] == 'R')) ||
             (id[0] == 'T' && id[1] == 'D' && id[2] == 'R'))
    { dst = m->year; dstLen = 16; }
    else if (id[0] == 'T' && id[1] == 'C' && (id[2] == 'O' || id[2] == 'N'))
    { dst = m->genre; dstLen = META_FIELD; }
    else if (id[0] == 'T' && id[1] == 'R' && (id[2] == 'C' || id[2] == 'K'))
    { dst = m->track; dstLen = 16; }
    else if (id[0] == 'C' && id[1] == 'O' && (id[2] == 'M' || id[2] == 'N'))
    {
        /* COMM: enc(1) + lang(3) + 描述(NUL 结尾) + 文本 */
        int p = 4, skip = (enc == 1 || enc == 2) ? 2 : 1;
        while (p + skip <= size)
        {
            int end = 1;
            if (enc == 1 || enc == 2)
                end = (p + 1 < size && data[p] == 0 && data[p + 1] == 0) ? 2 : 0;
            else
                end = (data[p] == 0) ? 1 : 0;
            if (end) { p += end; break; }
            p += skip;
        }
        if (p >= size) return 0;
        DecodeText(data + p, size - p, enc, m->comment, META_FIELD);
        return 1;
    }
    else return 0;

    if (overwrite || dst[0] == 0)
        DecodeText(data + 1, size - 1, enc, dst, dstLen);
    return 1;
}

static void ReadId3v2(TrackMeta *m, const unsigned char *b, int len)
{
    int ver, tagSize, pos, tagEnd;
    if (len < 10 || b[0] != 'I' || b[1] == 0) return;
    if (b[0] != 'I' || b[1] != 'D' || b[2] != '3') return;

    ver = b[3];
    if (ver < 2 || ver > 4) return;
    tagSize = SyncSafe(b + 6);
    if (tagSize <= 0) return;
    tagEnd = 10 + tagSize;
    if (tagEnd > len) tagEnd = len;

    pos = 10;
    if (b[5] & 0x40 && pos + 4 <= tagEnd)   /* 扩展头 */
        pos += (ver == 3) ? 4 + SyncSafe(b + pos) : SyncSafe(b + pos);

    while (pos + (ver == 2 ? 6 : 10) <= tagEnd)
    {
        char id[5];
        int fsize, hlen;
        if (ver == 2)
        {
            id[0] = (char)b[pos]; id[1] = (char)b[pos + 1]; id[2] = (char)b[pos + 2];
            id[3] = 0;
            fsize = ((int)b[pos + 3] << 16) | ((int)b[pos + 4] << 8) | b[pos + 5];
            hlen = 6;
        }
        else
        {
            id[0] = (char)b[pos]; id[1] = (char)b[pos + 1];
            id[2] = (char)b[pos + 2]; id[3] = (char)b[pos + 3];
            id[4] = 0;
            fsize = (ver == 4) ? SyncSafe(b + pos + 4) : (int)Be32(b + pos + 4);
            hlen = 10;
        }
        if (fsize <= 0 || pos + hlen + fsize > tagEnd) break;
        ApplyFrame(m, id, b + pos + hlen, fsize);
        pos += hlen + fsize;
    }
}

static void ReadId3v1(TrackMeta *m, const unsigned char *tag)
{
    WCHAR tmp[META_FIELD];
    unsigned g;
    if (tag[0] != 'T' || tag[1] != 'A' || tag[2] != 'G') return;
    DecodeText(tag + 3, 30, 0, tmp, META_FIELD);
    if (m->title[0] == 0) WcsCpy(m->title, tmp);
    DecodeText(tag + 33, 30, 0, tmp, META_FIELD);
    if (m->artist[0] == 0) WcsCpy(m->artist, tmp);
    DecodeText(tag + 63, 30, 0, tmp, META_FIELD);
    if (m->album[0] == 0) WcsCpy(m->album, tmp);
    DecodeText(tag + 93, 4, 0, tmp, META_FIELD);
    if (m->year[0] == 0) WcsCpy(m->year, tmp);
    if (m->comment[0] == 0)
    {
        if (tag[125] == 0 && tag[126] != 0)
        {
            IntToW(tag[126], m->track);
            DecodeText(tag + 97, 28, 0, tmp, META_FIELD);
            WcsCpy(m->comment, tmp);
        }
        else
            DecodeText(tag + 97, 30, 0, m->comment, META_FIELD);
    }
    g = tag[127];
    if (m->genre[0] == 0 && g < sizeof(s_genres) / sizeof(s_genres[0]))
        WcsCpy(m->genre, s_genres[g]);
}

/* ---- APEv2（MP3/APE 尾部标签，很多文件用它取代 ID3） ---- */

/* APEv2 键名大小写混用（Artist/ARTIST/artist），比较时忽略大小写 */
static int ApeKeyIs(const char *key, const char *want)
{
    while (*key && *want)
    {
        char a = (*key >= 'A' && *key <= 'Z') ? (char)(*key + 32) : *key;
        char b = (*want >= 'A' && *want <= 'Z') ? (char)(*want + 32) : *want;
        if (a != b) return 0;
        key++; want++;
    }
    return *key == 0 && *want == 0;
}

/* 把 APEv2 的 value 解码到字段：复用 DecodeText，只填空字段。
   APE flags 低 2 位：0/2=UTF-8、1=UTF-16(带BOM)、3=二进制(按UTF-8尽力解)。 */
static void ApeSet(WCHAR *dst, int dstLen, const unsigned char *val, int vlen,
                   unsigned flags)
{
    if (dst[0] != 0) return;             /* 已有值（ID3/前序 item）则不覆盖 */
    DecodeText(val, vlen, (flags & 3) == 1 ? 1 : 3, dst, dstLen);
}

/* 从文件尾缓冲区解析 APEv2，只填空字段。
   buf 为文件末尾数据（含可选的 ID3v1 尾块），返回是否读到有效 APE 标签。 */
static int ReadApe(TrackMeta *m, const unsigned char *buf, int len)
{
    int pos = -1, size, count, itemsEnd, p, i;
    if (len < 32) return 0;
    /* 从后往前找 APETAGEX footer（最后出现的那个） */
    for (i = len - 32; i >= 0; i--)
    {
        if (buf[i] == 'A' && buf[i + 1] == 'P' && buf[i + 2] == 'E' &&
            buf[i + 3] == 'T' && buf[i + 4] == 'A' && buf[i + 5] == 'G' &&
            buf[i + 6] == 'E' && buf[i + 7] == 'X')
        { pos = i; break; }
    }
    if (pos < 0) return 0;
    size = (int)Le32(buf + pos + 12);
    count = (int)Le32(buf + pos + 16);
    if (size < 32 || count <= 0 || count > 512) return 0;
    itemsEnd = pos - (size - 32);       /* items 起点 = footer - (size - footer32) */
    if (itemsEnd < 0 || itemsEnd >= pos) return 0;
    p = itemsEnd;
    for (i = 0; i < count && p + 8 <= pos; i++)
    {
        int vlen = (int)Le32(buf + p);       /* value 字节数，不含 key */
        unsigned flags = Le32(buf + p + 4);
        int z;
        p += 8;
        if (vlen < 0) break;
        z = p;
        while (z < pos && buf[z] != 0) z++; /* key 以 NUL 结尾 */
        if (z >= pos) break;
        if (z + 1 + vlen > pos) break;
        {
            const char *key = (const char *)buf + p;
            const unsigned char *val = buf + z + 1;
            WCHAR *fld = NULL;
            int fldLen = 0;
            /* 大小写不敏感比较（APE 键名大小写混用） */
            if (ApeKeyIs(key, "title"))       { fld = m->title; fldLen = META_FIELD; }
            else if (ApeKeyIs(key, "artist")) { fld = m->artist; fldLen = META_FIELD; }
            else if (ApeKeyIs(key, "album"))  { fld = m->album; fldLen = META_FIELD; }
            else if (ApeKeyIs(key, "year"))   { fld = m->year; fldLen = 16; }
            else if (ApeKeyIs(key, "genre"))  { fld = m->genre; fldLen = META_FIELD; }
            else if (ApeKeyIs(key, "track"))  { fld = m->track; fldLen = 16; }
            if (fld != NULL) ApeSet(fld, fldLen, val, vlen, flags);
        }
        p = z + 1 + vlen;                    /* 下一 item 起点 */
    }
    return 1;
}

/* 把 src 中已填、dst 中为空的字段补进 dst（用于 ID3 给 APE 让位） */
static void MergeMeta(TrackMeta *dst, const TrackMeta *src)
{
    if (dst->title[0] == 0)  WcsCpy(dst->title, src->title);
    if (dst->artist[0] == 0) WcsCpy(dst->artist, src->artist);
    if (dst->album[0] == 0)  WcsCpy(dst->album, src->album);
    if (dst->year[0] == 0)   WcsCpy(dst->year, src->year);
    if (dst->genre[0] == 0)  WcsCpy(dst->genre, src->genre);
    if (dst->track[0] == 0)  WcsCpy(dst->track, src->track);
    if (dst->comment[0] == 0) WcsCpy(dst->comment, src->comment);
}

/* ---- WMA / ASF 属性 ---- */
static const unsigned char s_guidHeader[16] = {
    0x30,0x26,0xB2,0x75,0x8E,0x66,0xCF,0x11,0xA6,0xD9,0x00,0xAA,0x00,0x62,0xCE,0x6C
};
static const unsigned char s_guidContentDesc[16] = {
    0x33,0x26,0xB2,0x75,0x8E,0x66,0xCF,0x11,0xA6,0xD9,0x00,0xAA,0x00,0x62,0xCE,0x6C
};
static const unsigned char s_guidExtDesc[16] = {
    0x40,0xA4,0xD0,0xD2,0x07,0xE3,0xD2,0x11,0x97,0xF0,0x00,0xA0,0xC9,0x5E,0xA8,0x50
};

static int GuidEq(const unsigned char *p, const unsigned char *g)
{
    int i;
    for (i = 0; i < 16; i++) if (p[i] != g[i]) return 0;
    return 1;
}
static unsigned short Le16(const unsigned char *p)
{
    return (unsigned short)((unsigned)p[0] | ((unsigned)p[1] << 8));
}
static unsigned Le32(const unsigned char *p)
{
    return (unsigned)p[0] | ((unsigned)p[1] << 8) |
           ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}
static DWORDLONG Le64(const unsigned char *p)
{
    return (DWORDLONG)Le32(p) | ((DWORDLONG)Le32(p + 4) << 32);
}

/* Content Description Object：5 个长度 + 依次排列的 UTF-16LE 字符串 */
static void AsfContentDesc(TrackMeta *m, const unsigned char *p, int len)
{
    int l[5], pos = 10, i;
    if (len < 10) return;
    for (i = 0; i < 5; i++) l[i] = Le16(p + i * 2);
    if (l[0] > 0 && pos + l[0] <= len && m->title[0] == 0)
        DecodeText(p + pos, l[0], 1, m->title, META_FIELD);
    pos += l[0];
    if (l[1] > 0 && pos + l[1] <= len && m->artist[0] == 0)
        DecodeText(p + pos, l[1], 1, m->artist, META_FIELD);
    pos += l[1];
}

/* Extended Content Description Object：WM/AlbumTitle、WM/Genre 等 */
static void AsfExtDesc(TrackMeta *m, const unsigned char *p, int len)
{
    int count, pos = 2, i;
    if (len < 2) return;
    count = Le16(p);
    for (i = 0; i < count && pos + 2 <= len; i++)
    {
        int nameLen = Le16(p + pos), type, valLen;
        WCHAR name[64], value[META_FIELD];
        pos += 2;
        if (nameLen <= 0 || pos + nameLen + 4 > len) return;
        DecodeText(p + pos, nameLen, 1, name, 64);
        pos += nameLen;
        type = Le16(p + pos);
        valLen = Le16(p + pos + 2);
        pos += 4;
        if (valLen < 0 || pos + valLen > len) return;
        if (type == 0)                       /* Unicode 字符串 */
        {
            DecodeText(p + pos, valLen, 1, value, META_FIELD);
            if (WcsCmpI(name, L"WM/AlbumTitle") == 0 && m->album[0] == 0)
                WcsCpy(m->album, value);
            else if (WcsCmpI(name, L"WM/Genre") == 0 && m->genre[0] == 0)
                WcsCpy(m->genre, value);
            else if (WcsCmpI(name, L"WM/Year") == 0 && m->year[0] == 0)
                WcsCpy(m->year, value);
            else if (WcsCmpI(name, L"WM/TrackNumber") == 0 && m->track[0] == 0)
                WcsCpy(m->track, value);
        }
        pos += valLen;
    }
}

static void ReadAsf(TrackMeta *m, const unsigned char *b, int len)
{
    int count, pos = 30, i;
    if (len < 30 || !GuidEq(b, s_guidHeader)) return;
    count = (int)Le32(b + 24);             /* 偏移 16..23 是头对象总大小 */
    for (i = 0; i < count && pos + 24 <= len; i++)
    {
        DWORDLONG sz = Le64(b + pos + 16);
        int dlen;
        if (sz < 24 || sz > META_BUF_MAX) return;
        dlen = (int)sz - 24;
        if (pos + (int)sz > len) return;
        if (GuidEq(b + pos, s_guidContentDesc)) AsfContentDesc(m, b + pos + 24, dlen);
        else if (GuidEq(b + pos, s_guidExtDesc)) AsfExtDesc(m, b + pos + 24, dlen);
        pos += (int)sz;
    }
}

/* ---- OGG / Vorbis 注释 ---- */
static void VorbisComment(TrackMeta *m, const unsigned char *p, int len)
{
    int pos, count, i;
    if (len < 4) return;
    pos = 4 + (int)Le32(p);                  /* 跳过 vendor 字符串 */
    if (pos + 4 > len) return;
    count = (int)Le32(p + pos);
    pos += 4;
    for (i = 0; i < count && pos + 4 <= len; i++)
    {
        int n = (int)Le32(p + pos), eq = -1, j;
        pos += 4;
        if (n <= 0 || pos + n > len) return;
        for (j = 0; j < n; j++)
            if (p[pos + j] == '=') { eq = j; break; }
        if (eq > 0)
        {
            WCHAR key[64];
            const unsigned char *val = p + pos + eq + 1;
            int vlen = n - eq - 1;
            DecodeText(p + pos, eq, 3, key, 64);
            if (WcsCmpI(key, L"TITLE") == 0 && m->title[0] == 0)
                DecodeText(val, vlen, 3, m->title, META_FIELD);
            else if (WcsCmpI(key, L"ARTIST") == 0 && m->artist[0] == 0)
                DecodeText(val, vlen, 3, m->artist, META_FIELD);
            else if (WcsCmpI(key, L"ALBUM") == 0 && m->album[0] == 0)
                DecodeText(val, vlen, 3, m->album, META_FIELD);
            else if (WcsCmpI(key, L"DATE") == 0 && m->year[0] == 0)
                DecodeText(val, vlen, 3, m->year, 16);
            else if (WcsCmpI(key, L"GENRE") == 0 && m->genre[0] == 0)
                DecodeText(val, vlen, 3, m->genre, META_FIELD);
            else if (WcsCmpI(key, L"TRACKNUMBER") == 0 && m->track[0] == 0)
                DecodeText(val, vlen, 3, m->track, 16);
        }
        pos += n;
    }
}

/* 先把 OGG 各页的 payload 拼成连续包流，再找 \x03vorbis 注释包 */
static void ReadOgg(TrackMeta *m, const unsigned char *b, int len)
{
    unsigned char *stream;
    int pos = 0, streamLen = 0, i;
    if (len < 27 || b[0] != 'O' || b[1] != 'g' || b[2] != 'g' || b[3] != 'S') return;
    stream = (unsigned char *)MemAlloc(len);
    if (stream == NULL) return;
    while (pos + 27 <= len)
    {
        int nseg = b[pos + 26], plen = 0;
        if (b[pos] != 'O' || b[pos + 1] != 'g' || b[pos + 2] != 'g' || b[pos + 3] != 'S') break;
        if (pos + 27 + nseg > len) break;
        for (i = 0; i < nseg; i++) plen += b[pos + 27 + i];
        if (pos + 27 + nseg + plen > len) break;
        if (streamLen + plen > len) break;
        memcpy(stream + streamLen, b + pos + 27 + nseg, plen);
        streamLen += plen;
        pos += 27 + nseg + plen;
    }
    for (i = 0; i + 7 <= streamLen; i++)
    {
        if (stream[i] == 0x03 && stream[i + 1] == 'v' && stream[i + 2] == 'o' &&
            stream[i + 3] == 'r' && stream[i + 4] == 'b' && stream[i + 5] == 'i' &&
            stream[i + 6] == 's')
        {
            VorbisComment(m, stream + i + 7, streamLen - i - 7);
            break;
        }
    }
    MemFree(stream);
}

/* ---- M4A / MP4 atoms（iTunes ilst） ---- */
static int A4Eq(const unsigned char *p, const char *t)
{
    return p[0] == (unsigned char)t[0] && p[1] == (unsigned char)t[1] &&
           p[2] == (unsigned char)t[2] && p[3] == (unsigned char)t[3];
}

/* 在一段 atom 列表里找指定类型，返回 payload 起点，并把 payload 长度写到 *plen。 */
static int AtomFind(const unsigned char *b, int len, const char *type, int *plen)
{
    int pos = 0;
    while (pos + 8 <= len)
    {
        unsigned sz = Be32(b + pos);
        int hlen = 8, typePos;
        if (sz == 1)                       /* 64 位大尺寸 */
        {
            if (pos + 16 > len) return -1;
            sz = (unsigned)(((DWORDLONG)Be32(b + pos + 8) << 32) | Be32(b + pos + 12));
            hlen = 16;
        }
        else if (sz == 0) sz = (unsigned)(len - pos);
        if (sz < (unsigned)hlen || pos + hlen > len) return -1;
        typePos = pos + (hlen == 8 ? 4 : 12);
        if (A4Eq(b + typePos, type))
        {
            /* 原子可能跨越读入缓冲（大文件只读前若干 MB），把长度截到已读入部分 */
            int avail = len - pos - hlen;
            *plen = (int)sz - hlen;
            if (*plen > avail) *plen = avail;
            return pos + hlen;
        }
        if (sz > (unsigned)(len - pos)) return -1;   /* 未找到且越界，无法继续 */
        pos += (int)sz;
    }
    return -1;
}

static void ReadM4a(TrackMeta *m, const unsigned char *b, int len)
{
    int moov, udta, meta, ilst, l, pos;
    moov = AtomFind(b, len, "moov", &l);
    if (moov < 0) return;
    udta = AtomFind(b + moov, l, "udta", &l);
    if (udta < 0) return;
    udta += moov;                          /* 逐级转成相对文件起的绝对偏移 */
    meta = AtomFind(b + udta, l, "meta", &l);
    if (meta < 0) return;
    meta += udta;
    meta += 4; l -= 4;                     /* meta 前 4 字节是 version/flags */
    if (l <= 0) return;
    ilst = AtomFind(b + meta, l, "ilst", &l);
    if (ilst < 0) return;
    ilst += meta;

    pos = 0;
    while (pos + 8 <= l)
    {
        unsigned sz = Be32(b + ilst + pos);
        int hlen = 8, dlen;
        if (sz == 1) { hlen = 16; sz = (unsigned)(((DWORDLONG)Be32(b + ilst + pos + 8) << 32) | Be32(b + ilst + pos + 12)); }
        else if (sz == 0) sz = (unsigned)(l - pos);
        if (sz < (unsigned)hlen || sz > (unsigned)(l - pos)) return;
        /* item 的直接载荷就是 data atom：size(4) + "data"(4) + 8 字节标志 + 值 */
        dlen = (int)sz - hlen - 8;
        if (dlen >= 8 && A4Eq(b + ilst + pos + hlen + 4, "data"))
        {
            const unsigned char *val = b + ilst + pos + hlen + 8 + 8;
            int vlen = dlen - 8;
            const unsigned char *id = b + ilst + pos + (hlen == 8 ? 4 : 12);
            if (id[0] == 0xA9 && id[1] == 'n' && id[2] == 'a' && id[3] == 'm' && m->title[0] == 0)
                DecodeText(val, vlen, 3, m->title, META_FIELD);
            else if (id[0] == 0xA9 && id[1] == 'A' && id[2] == 'R' && id[3] == 'T' && m->artist[0] == 0)
                DecodeText(val, vlen, 3, m->artist, META_FIELD);
            else if (A4Eq(id, "aART") && m->artist[0] == 0)
                DecodeText(val, vlen, 3, m->artist, META_FIELD);
            else if (id[0] == 0xA9 && id[1] == 'a' && id[2] == 'l' && id[3] == 'b' && m->album[0] == 0)
                DecodeText(val, vlen, 3, m->album, META_FIELD);
            else if (id[0] == 0xA9 && id[1] == 'd' && id[2] == 'a' && id[3] == 'y' && m->year[0] == 0)
                DecodeText(val, vlen, 3, m->year, 16);
            else if (id[0] == 0xA9 && id[1] == 'g' && id[2] == 'e' && id[3] == 'n' && m->genre[0] == 0)
                DecodeText(val, vlen, 3, m->genre, META_FIELD);
            else if (A4Eq(id, "trkn") && m->track[0] == 0 && vlen >= 4)
            {
                int n = (int)((unsigned)val[2] << 8 | val[3]);
                if (n > 0) IntToW(n, m->track);
            }
        }
        pos += (int)sz;
    }
}

static int PathExtIs(const WCHAR *path, const WCHAR *ext)
{
    const WCHAR *dot = NULL;
    while (*path != 0)
    {
        if (*path == L'.') dot = path;
        path++;
    }
    return dot != NULL && WcsCmpI(dot, ext) == 0;
}

/* 读取本地标签：MP3/APE/FLAC 按 APEv2 → ID3v2 → ID3v1 取并只填空缺字段；
   WMA/OGG/M4A 走各自的容器解析。 */
void Meta_Load(TrackMeta *m, const WCHAR *path, int durationMs)
{
    HANDLE h;
    DWORD got = 0, low, high;
    unsigned char head[10], tail[128];
    unsigned char *buf = NULL, *tailBuf = NULL;
    TrackMeta tmp;
    int len, isWma, isOgg, isM4a;

    ZeroMem(m, sizeof(TrackMeta));
    m->durationMs = durationMs;
    PathName(path, m->file, MAX_PATH);
    PathDir(path, m->dir, MAX_PATH);

    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;

    low = GetFileSize(h, &high);
    if (low != INVALID_FILE_SIZE || GetLastError() == NO_ERROR)
        m->size = ((DWORDLONG)high << 32) | low;

    isWma = PathExtIs(path, L".wma");
    isOgg = PathExtIs(path, L".ogg");
    isM4a = PathExtIs(path, L".m4a") || PathExtIs(path, L".mp4");
    if (isWma || isOgg || isM4a)
    {
        int cap = isM4a ? META_BUF_MAX : 256 * 1024;
        if (low != INVALID_FILE_SIZE && (int)low > 0 && (int)low < cap) cap = (int)low;
        buf = (unsigned char *)MemAlloc(cap);
        if (buf != NULL)
        {
            SetFilePointer(h, 0, NULL, FILE_BEGIN);
            if (ReadFile(h, buf, cap, &got, NULL) && got > 0)
            {
                if (isWma) ReadAsf(m, buf, (int)got);
                else if (isOgg) ReadOgg(m, buf, (int)got);
                else ReadM4a(m, buf, (int)got);
            }
            MemFree(buf);
        }
    }
    else
    {
        /* 1) APEv2 优先：读文件尾 256KB，解析其中的 APE 标签填入 m */
        {
            int cap = 256 * 1024;
            if (low != INVALID_FILE_SIZE && (int)low > 0 && (int)low < cap) cap = (int)low;
            tailBuf = (unsigned char *)MemAlloc(cap);
            if (tailBuf != NULL)
            {
                SetFilePointer(h, -cap, NULL, FILE_END);
                if (ReadFile(h, tailBuf, cap, &got, NULL) && got > 0)
                    ReadApe(m, tailBuf, (int)got);
                MemFree(tailBuf);
                tailBuf = NULL;
            }
        }
        /* 2) ID3v2 读进临时结构，只把 APE 没填的字段补进来。
               上一步读 APEv2 把文件指针移到了文件尾，这里必须回到开头。 */
        ZeroMem(&tmp, sizeof(tmp));
        SetFilePointer(h, 0, NULL, FILE_BEGIN);
        if (ReadFile(h, head, 10, &got, NULL) && got == 10 &&
            head[0] == 'I' && head[1] == 'D' && head[2] == '3')
        {
            len = SyncSafe(head + 6) + 10;
            if (len > 10 && len <= META_BUF_MAX)
            {
                buf = (unsigned char *)MemAlloc(len);
                if (buf != NULL)
                {
                    SetFilePointer(h, 0, NULL, FILE_BEGIN);
                    if (ReadFile(h, buf, len, &got, NULL) && got == (DWORD)len)
                        ReadId3v2(&tmp, buf, len);
                    MemFree(buf);
                    buf = NULL;
                }
            }
        }
        MergeMeta(m, &tmp);
        /* 3) ID3v1 兜底（本身只填空字段） */
        if (low >= 128 &&
            SetFilePointer(h, -128, NULL, FILE_END) != INVALID_SET_FILE_POINTER &&
            ReadFile(h, tail, 128, &got, NULL) && got == 128)
            ReadId3v1(m, tail);
    }

    CloseHandle(h);
}

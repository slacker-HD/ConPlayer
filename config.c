/* conplayer.ini 配置读写：EXE 同目录的可读 INI。
   首次运行迁移旧版二进制 conplayer.cfg，写入成功后删除旧文件。 */
#include "config.h"

#define INI_SECTION L"ConPlayer"
#define INI_NAME    L"conplayer.ini"
#define INI_TMP     L"conplayer.ini.tmp"
#define LEGACY_NAME L"conplayer.cfg"

/* ---- legacy binary layout (read-only migration) ---- */
#define CFG_MAGIC        0x43504331u
#define CFG_VERSION      2u
#define CFG_VERSION1     1u
#define CFG_OFF_MODE     8
#define CFG_OFF_VOL      12
#define CFG_OFF_SUM      16
#define CFG_OFF_SPLIT    20
#define CFG_OFF_MUSIC_V1 20
#define CFG_OFF_LRC_V1   (CFG_OFF_MUSIC_V1 + MAX_PATH * 2)
#define CFG_SIZE_V1      (CFG_OFF_LRC_V1 + MAX_PATH * 2)
#define CFG_OFF_MUSIC_V2 24
#define CFG_OFF_LRC_V2   (CFG_OFF_MUSIC_V2 + MAX_PATH * 2)
#define CFG_SIZE_V2      (CFG_OFF_LRC_V2 + MAX_PATH * 2)

static WCHAR g_iniWritePath[MAX_PATH];

static int ClampInt(int v, int lo, int hi, int def)
{
    return (v >= lo && v <= hi) ? v : def;
}

/* ---- INI helpers ---- */

static int GetInt(const WCHAR *key, int def)
{
    WCHAR path[MAX_PATH];
    ExeFilePath(path, INI_NAME);
    return (int)GetPrivateProfileIntW(INI_SECTION, key, def, path);
}

static void GetStr(const WCHAR *key, WCHAR *dst, int dstLen)
{
    WCHAR path[MAX_PATH];
    dst[0] = 0;
    ExeFilePath(path, INI_NAME);
    GetPrivateProfileStringW(INI_SECTION, key, L"", dst, dstLen, path);
}

static void PutInt(const WCHAR *key, int value)
{
    WCHAR buf[32];
    IntToW(value, buf);
    WritePrivateProfileStringW(INI_SECTION, key, buf, g_iniWritePath);
}

static void PutStr(const WCHAR *key, const WCHAR *value)
{
    WritePrivateProfileStringW(INI_SECTION, key, value, g_iniWritePath);
}

/* WritePrivateProfileStringW 只有在文件已是 Unicode 时才写 UTF-16LE；
   先写一个 BOM，保证中文路径不会被折成 ANSI 代码页。 */
static BOOL CreateUnicodeIni(const WCHAR *path)
{
    HANDLE h;
    WORD bom = 0xFEFF;
    DWORD got = 0;
    h = CreateFileW(path, GENERIC_WRITE, 0, NULL,
                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    WriteFile(h, &bom, 2, &got, NULL);
    CloseHandle(h);
    return got == 2;
}

static void WriteAllSettings(const Config *cfg)
{
    PutInt(L"Mode", cfg->mode);
    PutInt(L"Volume", cfg->volume);
    PutInt(L"SplitPct", cfg->splitPct);
    PutInt(L"AutoResume", cfg->autoResume);
    PutInt(L"Fade", cfg->fade);
    PutInt(L"Language", cfg->lang);
    PutInt(L"PanelView", cfg->infoView);
    PutStr(L"MusicDir", cfg->musicDir);
    PutStr(L"LrcDir", cfg->lrcDir);
    PutStr(L"PlaylistFile", cfg->m3uFile);
    PutInt(L"M3uMode", cfg->m3uMode);
}

static void LoadIni(Config *cfg)
{
    WCHAR dir[MAX_PATH];

    cfg->mode = ClampInt(GetInt(L"Mode", cfg->mode),
                         MODE_SING, MODE_RAND, cfg->mode);
    cfg->volume = ClampInt(GetInt(L"Volume", cfg->volume), 0, 100, cfg->volume);
    cfg->splitPct = ClampInt(GetInt(L"SplitPct", cfg->splitPct),
                             10, 90, cfg->splitPct);
    cfg->autoResume = ClampInt(GetInt(L"AutoResume", cfg->autoResume),
                               0, 1, cfg->autoResume);
    cfg->fade = ClampInt(GetInt(L"Fade", cfg->fade), 0, 1, cfg->fade);
    cfg->lang = ClampInt(GetInt(L"Language", cfg->lang), 0, 1, cfg->lang);
    cfg->infoView = ClampInt(GetInt(L"PanelView", cfg->infoView),
                             0, 1, cfg->infoView);

    GetStr(L"MusicDir", dir, MAX_PATH);
    if (dir[0] != 0 && DirExists(dir)) WcsCpy(cfg->musicDir, dir);

    GetStr(L"LrcDir", dir, MAX_PATH);
    if (dir[0] != 0 && DirExists(dir)) WcsCpy(cfg->lrcDir, dir);

    GetStr(L"PlaylistFile", dir, MAX_PATH);
    if (dir[0] != 0 && GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES)
        WcsCpy(cfg->m3uFile, dir);
    cfg->m3uMode = ClampInt(GetInt(L"M3uMode", cfg->m3uMode), 0, 1, cfg->m3uMode);
}

/* ---- legacy binary migration ---- */

static unsigned LegacyChecksum(const unsigned char *b, int headEnd)
{
    unsigned sum = 0;
    int i;
    for (i = 0; i < headEnd; i += 4)
    {
        unsigned v;
        if (i == CFG_OFF_SUM) continue;
        v = (unsigned)b[i] |
            ((unsigned)b[i + 1] << 8) |
            ((unsigned)b[i + 2] << 16) |
            ((unsigned)b[i + 3] << 24);
        sum += v;
    }
    return sum;
}

static unsigned LegacyReadU32(const unsigned char *b, int off)
{
    return (unsigned)b[off] | ((unsigned)b[off + 1] << 8) |
           ((unsigned)b[off + 2] << 16) | ((unsigned)b[off + 3] << 24);
}

static int LegacyReadStr(const unsigned char *b, int off, WCHAR *out)
{
    int i;
    out[0] = 0;
    for (i = 0; i < MAX_PATH; i++)
    {
        WCHAR ch = (WCHAR)(b[off + i * 2] | (b[off + i * 2 + 1] << 8));
        if (ch == 0) return 1;
        out[i] = ch;
        out[i + 1] = 0;
    }
    return 0;
}

static BOOL LoadLegacy(Config *cfg)
{
    WCHAR path[MAX_PATH], dir[MAX_PATH];
    unsigned char *b = NULL;
    int len = 0, ver, musicOff, lrcOff, headEnd, v;

    ExeFilePath(path, LEGACY_NAME);
    if (!ReadWholeFile(path, (void **)&b, &len) || b == NULL)
    {
        if (b != NULL) MemFree(b);
        return FALSE;
    }
    if (LegacyReadU32(b, 0) != CFG_MAGIC)
    {
        MemFree(b);
        return FALSE;
    }

    ver = (int)LegacyReadU32(b, 4);
    if (ver == CFG_VERSION && len == CFG_SIZE_V2)
    {
        musicOff = CFG_OFF_MUSIC_V2;
        lrcOff = CFG_OFF_LRC_V2;
        headEnd = CFG_OFF_MUSIC_V2;
    }
    else if (ver == CFG_VERSION1 && len == CFG_SIZE_V1)
    {
        musicOff = CFG_OFF_MUSIC_V1;
        lrcOff = CFG_OFF_LRC_V1;
        headEnd = CFG_OFF_MUSIC_V1;
    }
    else
    {
        MemFree(b);
        return FALSE;
    }
    if (LegacyReadU32(b, CFG_OFF_SUM) != LegacyChecksum(b, headEnd))
    {
        MemFree(b);
        return FALSE;
    }

    v = (int)LegacyReadU32(b, CFG_OFF_MODE);
    if (v >= MODE_SING && v <= MODE_RAND) cfg->mode = v;
    v = (int)LegacyReadU32(b, CFG_OFF_VOL);
    cfg->volume = ClampInt(v, 0, 100, cfg->volume);
    if (ver == CFG_VERSION)
    {
        v = (int)LegacyReadU32(b, CFG_OFF_SPLIT);
        cfg->splitPct = ClampInt(v, 10, 90, cfg->splitPct);
    }
    if (LegacyReadStr(b, lrcOff, dir) && dir[0] != 0 && DirExists(dir))
        WcsCpy(cfg->lrcDir, dir);
    if (LegacyReadStr(b, musicOff, dir) && dir[0] != 0 && DirExists(dir))
        WcsCpy(cfg->musicDir, dir);
    MemFree(b);
    return TRUE;
}

/* ---- public API ---- */

void Config_Init(Config *cfg)
{
    cfg->mode = MODE_MULP;
    cfg->volume = 100;
    cfg->splitPct = 50;
    cfg->autoResume = 1;
    cfg->fade = 0;
    cfg->lang = 0;
    cfg->infoView = 0;
    cfg->musicDir[0] = 0;
    cfg->lrcDir[0] = 0;
    cfg->m3uFile[0] = 0;
    cfg->m3uMode = 0;
}

void Config_Load(Config *cfg)
{
    WCHAR ini[MAX_PATH];
    ExeFilePath(ini, INI_NAME);
    if (GetFileAttributesW(ini) != INVALID_FILE_ATTRIBUTES)
    {
        LoadIni(cfg);
        return;
    }
    if (LoadLegacy(cfg)) Config_Save(cfg);   /* 一次性迁移到 INI */
}

void Config_Save(const Config *cfg)
{
    WCHAR ini[MAX_PATH], tmp[MAX_PATH], legacy[MAX_PATH];

    ExeFilePath(ini, INI_NAME);
    ExeFilePath(tmp, INI_TMP);
    ExeFilePath(legacy, LEGACY_NAME);
    /* 先写临时文件，再原子替换，避免写坏用户配置。 */
    DeleteFileW(tmp);
    if (CreateUnicodeIni(tmp))
    {
        WcsCpy(g_iniWritePath, tmp);
        WriteAllSettings(cfg);
        if (MoveFileExW(tmp, ini,
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            DeleteFileW(legacy);
            return;
        }
    }

    /* 回退：INI 被占用等情况下直接原地重写。 */
    DeleteFileW(ini);
    CreateUnicodeIni(ini);
    WcsCpy(g_iniWritePath, ini);
    WriteAllSettings(cfg);
    DeleteFileW(legacy);
}

#ifndef APP_H
#define APP_H

#include "base.h"
#include "tui.h"
#include "player.h"
#include "playlist.h"
#include "lrc.h"
#include "lyrics_dl.h"
#include "meta.h"
#include "wiki.h"
#include "config.h"

#define RECENT_MAX 50
#define NEXT_Q_MAX 64
#define STATS_MAX 8192

#define VIEW_ALL    0
#define VIEW_FAV    1
#define VIEW_RECENT 2

/* 切歌淡出淡入状态机：IDLE -> OUT -> NEXT(瞬时) -> IN -> IDLE */
#define FADE_IDLE 0
#define FADE_OUT  1
#define FADE_NEXT 2
#define FADE_IN   3

/* 信息行标签：渲染时记录命中矩形，鼠标悬停到标签上才响应点击/滚轮 */
enum { ITAG_PREV = 0, ITAG_PLAY, ITAG_NEXT,
       ITAG_VOL, ITAG_MODE, ITAG_AUTO, ITAG_FADE, ITAG_SLEEP,
       ITAG_VIEW, ITAG_COUNT };
typedef struct { int x, w; } InfoTag;   /* w=0 表示该标签未显示（窄窗口省略） */

typedef struct
{
    WCHAR path[MAX_PATH];
    int count;
    WCHAR last[24];             /* YYYY-MM-DD HH:MM */
} PlayStat;

typedef struct
{
    TUI tui;
    Player player;
    Playlist pl;
    Lrc lrc;
    LyricsDl lyricsDl;
    TrackMeta meta;             /* 当前曲目的本地 ID3 信息 */
    WikiInfo wiki;              /* 歌手百科信息（按 W 触发，仅信息页查询） */
    WCHAR wikiArtist[128];      /* 已查询过的歌手名，避免重复请求 */
    int wikiScroll;             /* 简介滚动行偏移 */
    int wikiRetry;              /* 查询失败自动重试次数 */
    int infoView;               /* 歌词区显示：0=歌词 1=曲目信息 */
    int sel;
    int listTop;
    int quit;
    int mode;
    int lastLrc;
    int listW;
    int listH;
    int listY;
    int lrcX;
    int lrcW;
    int splitPct;               /* 分隔线位置百分比 10..90，持久化 */
    int autoResume;             /* 载入上次曲目后是否自动播放；恢复曲目始终开启 */
    int fade;                   /* 切歌淡出淡入开关，持久化 */
    int fadeStage;              /* FADE_IDLE/OUT/NEXT/IN */
    DWORD fadeStart;            /* 当前阶段起始 tick */
    int fadeFromVol;            /* 淡出起始音量（用户音量） */
    int fadePendingIdx;         /* 淡出结束后要播放的真实索引，-1=无 */
    int fadePendingRecord;      /* 该次切歌是否记入历史/最近 */
    int dragging;               /* 是否正在拖动分隔线 */
    int *viewIdx;               /* 过滤视图：视图位置 -> 真实索引；NULL=不过滤 */
    int viewCount;              /* 过滤结果数量 */
    WCHAR search[128];          /* 即时搜索关键词 */
    int searching;              /* 是否正在输入搜索词 */
    int viewMode;               /* VIEW_ALL / VIEW_FAV / VIEW_RECENT */
    WCHAR recent[RECENT_MAX][MAX_PATH];  /* 最近播放路径，最新在前 */
    int recentCount;
    WCHAR **fav;                /* 收藏曲目绝对路径 */
    int favCount;
    int favCap;
    PlayStat *stats;            /* 播放统计：路径 / 次数 / 上次播放时间 */
    int statsCount;
    int statsCap;
    int *hist;                  /* 播放历史（真实索引，供随机模式前进/回退） */
    int histCount;
    int histCap;
    int histPos;                /* 当前在历史中的位置，-1 表示无历史 */
    int *shuffle;               /* 随机洗牌序（真实索引，一轮不重复） */
    int shuffleCount;
    int shufflePos;             /* 洗牌序当前位置 */
    int nextQ[NEXT_Q_MAX];      /* 下一首临时队列（真实索引） */
    int nextQCount;
    DWORD sleepUntil;           /* 睡眠定时截止 tick，0=未设置 */
    DWORD lastTick;
    DWORD playTick;
    DWORD msgTick;
    WCHAR msg[160];
    InfoTag infoTags[ITAG_COUNT];  /* 信息行标签命中矩形（每帧渲染时更新） */
    WCHAR listPath[MAX_PATH];   /* 已扫描的音乐根目录（持久化） */
    WCHAR lrcDir[MAX_PATH];
    WCHAR m3uFile[MAX_PATH];    /* 启动时导入的 M3U/M3U8（持久化） */
    int m3uMode;                /* 0=追加到音乐库 1=替换播放列表 */
} App;

/* 跨模块接口（拆分 app.c 后由各模块实现） */
void AutoNext(App *a);
void BarLine(TUI *t, int x, int y, int avail, WORD attr, const WCHAR *s);
void ClearSearch(App *a);
void CurrentTrack(App *a, WCHAR *out);
void DebugPause(void);
void DeleteCurrentLyrics(App *a);
void FadeAbort(App *a);
void FadeReset(App *a);
void FadeToggle(App *a);
void FadeUpdate(App *a, DWORD now);
int DispWidth(const WCHAR *s);
int DrawTag(TUI *t, int col, int y, int innerW, const WCHAR *text);
void EntryPoint(void);
void FavClear(App *a);
int FavContains(App *a, const WCHAR *path);
void FavLoad(App *a);
void FavToggle(App *a, const WCHAR *path);
int FindTrackIndex(App *a, const WCHAR *path);
void FormatClock(WCHAR *out, int full);
void FormatOffset(int ms, WCHAR *out);
void FormatTime(int ms, WCHAR *out);
void HistClear(App *a);
void HistPush(App *a, int idx);
int IsNavKey(int k);
const WCHAR *NextToken(const WCHAR *p, WCHAR *out, int len);
void PlayIndex(App *a, int idx, int record);
void ProgressGeom(App *a, const WCHAR *status, int *xOut, int *bwOut);
void ProgressText(int pos, int len, WCHAR *status);
BOOL Prompt(App *a, const WCHAR *label, WCHAR *out, int outLen);
void QueueClear(App *a);
void QueueToggle(App *a, int idx);
void RebuildView(App *a);
void RecentAdd(App *a, const WCHAR *path);
void RecentLoad(App *a);
void RequestPlay(App *a, int idx, int record);
void Render(App *a);
void ResetView(App *a);
void ResumeLoad(App *a);
void ResumeSave(App *a);
void SaveConfig(App *a);
int SepToPct(App *a, int sepX);
void SetMsg(App *a, const WCHAR *s);
void SetViewMode(App *a, int mode);
void ShowAbout(App *a);
void ShowHelp(App *a);
int ShowLyricPreview(App *a);
void ShowStats(App *a);
void ShuffleClear(App *a);
void StatsClear(App *a);
int StatsCount(App *a, const WCHAR *path);
const WCHAR *StatsLast(App *a, const WCHAR *path);
void StatsLoad(App *a);
void StatsRecord(App *a, const WCHAR *path);
void SkipByMode(App *a, int next);
void TruncCpy(WCHAR *dst, const WCHAR *src, int max);
void TryLoadLrc(App *a, const WCHAR *file);
int ViewCount(App *a);
int ViewPos(App *a, int real);
int ViewReal(App *a, int pos);
int WikiRefresh(App *a);            /* 切歌后更新信息页；0=无需查询 1=已有结果 2=已发起查询 */

#endif

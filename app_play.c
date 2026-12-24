/* ConPlayer - 播放控制：历史/洗牌/队列/模式切换与歌词联动。 */
#include "app.h"
#include "version.h"
#include "lang.h"

static DWORD s_randSeed = 12345;   /* 洗牌前再注入时间/进程熵，避免每次启动同一序列 */
/* ---- 播放历史：随机模式下 ,/. 按真正听过的顺序回退/前进 ------------ */
#define HIST_CAP_INIT 256
#define HIST_CAP_MAX  65536

void TryLoadLrc(App *a, const WCHAR *file)
{
    WCHAR name[MAX_PATH], path[MAX_PATH];
    /* 歌词变化时作废影子帧：局部帧弹窗叠加后 TUI_CONT 续格记录可能与实际
       屏幕失同步，下一帧强制全量重写一次，避免上一首的歌词残留在歌词区。 */
    TuiInvalidate(&a->tui);
    LrcDone(&a->lrc);
    LrcInit(&a->lrc);
    LrcNameFor(file, name);
    if (a->lrcDir[0] != 0)
    {
        PathJoin(path, MAX_PATH, a->lrcDir, name);
        if (LrcLoad(&a->lrc, path)) return;
    }
    PathDir(file, path, MAX_PATH);
    PathJoin(path, MAX_PATH, path, name);
    if (LrcLoad(&a->lrc, path)) return;

    WcsCpy(path, L".\\Lrc\\");
    WcsCat(path, name);
    LrcLoad(&a->lrc, path);
}

void CurrentTrack(App *a, WCHAR *out)
{
    out[0] = 0;
    if (a->player.open && a->player.path[0] != 0)
    {
        WcsCpy(out, a->player.path);
        return;
    }
    if (a->pl.items != NULL && a->sel >= 0 && a->sel < a->pl.count)
        WcsCpy(out, a->pl.items[a->sel]);
}

/* 收集一个真实存在、且尚未记录的歌词文件候选路径。 */
static void AddLrcCandidate(WCHAR paths[][MAX_PATH], int *count, const WCHAR *path)
{
    int j;
    if (*count >= 3) return;
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return;
    for (j = 0; j < *count; j++)
        if (WcsCmpI(paths[j], path) == 0) return;   /* 三处可能指向同一文件 */
    WcsCpy(paths[*count], path);
    (*count)++;
}

/* 删除当前曲目的歌词文件：歌词目录 / mp3 同目录 / .\Lrc\ 三处同名文件全部列出，
   弹窗二次确认后逐个删除；删除成功即清空歌词显示。 */
void DeleteCurrentLyrics(App *a)
{
    WCHAR track[MAX_PATH], name[MAX_PATH], dir[MAX_PATH];
    WCHAR paths[3][MAX_PATH], line[MAX_PATH], msg[200];
    int count = 0, i, key, mx, my, w, h, x, y, row, deleted = 0, failed = 0;
    int W = a->tui.cols, H = a->tui.rows;

    CurrentTrack(a, track);
    if (track[0] == 0)
    {
        SetMsg(a, UI(NO_TRACK_DEL_LRC));
        return;
    }
    LrcNameFor(track, name);
    if (a->lrcDir[0] != 0)
    {
        PathJoin(dir, MAX_PATH, a->lrcDir, name);
        AddLrcCandidate(paths, &count, dir);
    }
    PathDir(track, dir, MAX_PATH);
    PathJoin(dir, MAX_PATH, dir, name);
    AddLrcCandidate(paths, &count, dir);
    WcsCpy(dir, L".\\Lrc");
    PathJoin(dir, MAX_PATH, dir, name);
    AddLrcCandidate(paths, &count, dir);

    if (count == 0)
    {
        SetMsg(a, UI(NO_LRC_FILE));
        return;
    }

    /* 确认弹窗：列出所有待删文件 */
    w = W - 6;
    if (w > 88) w = 88;
    if (w < 40) w = 40;
    if (w > W - 2) w = W - 2;
    h = 7 + count;
    if (h > H - 2) h = H - 2;
    if (h < 9) h = 9;
    x = (W - w) / 2;
    y = (H - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    TuiBeginPartial(&a->tui);
    TuiBox(&a->tui, x, y, w, h, ATTR_BORDER);
    TuiPrintAt(&a->tui, x + 2, y + 1, ATTR_TITLE, UI(DLG_DEL_TITLE));
    row = y + 3;
    for (i = 0; i < count && row < y + h - 2; i++)
    {

        TruncCpy(line, paths[i], w - 4);
        TuiPrintAt(&a->tui, x + 2, row, ATTR_INFO, line);
        row++;
    }
    TuiPrintAt(&a->tui, x + 2, y + h - 2, ATTR_LYRIC_NEAR,
               UI(DLG_DEL_HINT));
    TuiEnd(&a->tui);
    TuiWait(&a->tui, &key, &mx, &my);
    if (key != 13 && key != 'y' && key != 'Y')
    {
        SetMsg(a, UI(DEL_CANCELLED));
        return;
    }

    for (i = 0; i < count; i++)
    {
        if (DeleteFileW(paths[i])) deleted++;
        else failed++;
    }
    if (deleted > 0)
    {
        LrcDone(&a->lrc);
        LrcInit(&a->lrc);              /* 清掉已加载的错误歌词显示 */
        a->lastLrc = -1;
    }
    WcsCpy(msg, UI(DEL_DONE));
    IntToW(deleted, msg + WcsLen(msg));
    if (failed > 0)
    {
        WcsCat(msg, UI(DEL_FAIL_PART));
        IntToW(failed, msg + WcsLen(msg));
        WcsCat(msg, UI(DEL_ITEM));
    }
    else WcsCat(msg, UI(DEL_FILES));
    SetMsg(a, msg);
}

void HistClear(App *a)
{
    if (a->hist != NULL) MemFree(a->hist);
    a->hist = NULL;
    a->histCount = 0;
    a->histCap = 0;
    a->histPos = -1;
}

/* 记录一次新播放：丢弃当前位置之后的"未来"，再追加 */
void HistPush(App *a, int idx)
{
    int newCap;
    int *grown;
    /* App 由 ZeroMem 初始化时 histPos 是 0 而非 -1，首次记录必须归位 */
    if (a->hist == NULL)
    {
        a->histCount = 0;
        a->histPos = -1;
    }
    a->histCount = a->histPos + 1;
    if (a->histCount >= a->histCap)
    {
        newCap = (a->histCap == 0) ? HIST_CAP_INIT : a->histCap * 2;
        if (newCap > HIST_CAP_MAX) newCap = HIST_CAP_MAX;
        if (a->histCount >= newCap) return;
        grown = (int *)MemRealloc(a->hist, newCap * (int)sizeof(int));
        if (grown == NULL) return;
        a->hist = grown;
        a->histCap = newCap;
    }
    a->hist[a->histCount++] = idx;
    a->histPos = a->histCount - 1;
}

static int HistPrev(App *a)
{
    if (a->hist == NULL || a->histPos <= 0) return -1;
    a->histPos--;
    return a->hist[a->histPos];
}

static int HistNext(App *a)
{
    if (a->hist == NULL || a->histPos < 0 ||
        a->histPos >= a->histCount - 1) return -1;
    a->histPos++;
    return a->hist[a->histPos];
}

/* record=1 记入历史/最近；沿历史前进回退时传 0，避免截断"未来" */
void PlayIndex(App *a, int idx, int record)
{
    WCHAR msg[160], name[MAX_PATH];
    if (a->pl.items == NULL || idx < 0 || idx >= a->pl.count) return;
    a->sel = idx;
    /* 焦点跟随：播放的曲目若不在当前过滤结果里，重置视图让它可见 */
    if (a->viewIdx != NULL && ViewPos(a, idx) < 0) ResetView(a);
    a->lastLrc = -1;
    if (!PlayerOpen(&a->player, a->pl.items[idx]))
    {
        if (a->fadeStage == FADE_NEXT) FadeReset(a);
        SetMsg(a, UI(CANNOT_OPEN));
        return;
    }
    TryLoadLrc(a, a->pl.items[idx]);
    Meta_Load(&a->meta, a->pl.items[idx], PlayerLength(&a->player));
    WikiRefresh(a);                  /* 仅信息页自动更新，歌词页不联网 */
    /* PlayerOpen 会按用户音量恢复实际音量；淡入场景先压到 0 再播放 */
    if (a->fadeStage == FADE_NEXT) PlayerSetVolumeSilent(&a->player, 0);
    PlayerPlay(&a->player);
    if (a->fadeStage == FADE_NEXT)
    {
        a->fadeStage = FADE_IN;
        a->fadeStart = GetTickCount();
    }
    a->playTick = GetTickCount();
    PathName(a->pl.items[idx], name, MAX_PATH);
    WcsCpy(msg, UI(PLAYING));
    TruncCpy(msg + WcsLen(msg), name, 100);
    SetMsg(a, msg);
    if (record)
    {
        HistPush(a, idx);
        RecentAdd(a, a->pl.items[idx]);
        StatsRecord(a, a->pl.items[idx]);
    }
}

/* ---- 切歌淡出淡入：不影响用户音量值，只驱动 MCI 实际音量 ------------ */
#define FADE_STEP_MS 800        /* 淡出、淡入各 800ms */

/* 取消动画并恢复实际音量，不切歌 */
void FadeReset(App *a)
{
    a->fadeStage = FADE_IDLE;
    a->fadePendingIdx = -1;
    a->fadePendingRecord = 0;
    if (a->player.open) PlayerSetVolumeSilent(&a->player, a->player.volume);
}

/* 用户手动调音量/静音：立即完成待切歌，避免动画覆盖用户的操作 */
void FadeAbort(App *a)
{
    int stage = a->fadeStage;
    int idx = a->fadePendingIdx;
    int record = a->fadePendingRecord;
    a->fadeStage = FADE_IDLE;
    a->fadePendingIdx = -1;
    if (stage == FADE_OUT && idx >= 0 && idx < a->pl.count)
        PlayIndex(a, idx, record);
    if (a->player.open) PlayerSetVolumeSilent(&a->player, a->player.volume);
}

/* 所有切歌入口：开启时先渐弱当前曲目，结束后切歌并渐强 */
void RequestPlay(App *a, int idx, int record)
{
    if (!a->fade)
    {
        PlayIndex(a, idx, record);
        return;
    }
    if (a->fadeStage != FADE_IDLE) FadeReset(a);   /* 连续切歌：最后一次生效 */
    if (a->player.open && PlayerMode(&a->player) == PLAYER_PLAYING)
    {
        a->fadeStage = FADE_OUT;
        a->fadeStart = GetTickCount();
        a->fadeFromVol = a->player.volume > 0 ? a->player.volume : a->player.lastVol;
        if (a->fadeFromVol <= 0) a->fadeFromVol = 100;
        a->fadePendingIdx = idx;
        a->fadePendingRecord = record;
        return;
    }
    /* 没有正在播放的曲目（自然结束/暂停/未开始）：直接淡入 */
    a->fadeStage = FADE_NEXT;
    PlayIndex(a, idx, record);
}

void FadeToggle(App *a)
{
    a->fade = !a->fade;
    if (!a->fade) FadeReset(a);
    SaveConfig(a);
    SetMsg(a, a->fade ? UI(FADE_ON_MSG) : UI(FADE_OFF_MSG));
}

void FadeUpdate(App *a, DWORD now)
{
    int elapsed, vol;
    if (a->fadeStage == FADE_IDLE) return;
    elapsed = (int)(now - a->fadeStart);
    if (elapsed < 0) elapsed = 0;               /* tick 回绕 */

    if (a->fadeStage == FADE_OUT)
    {
        vol = a->fadeFromVol * (FADE_STEP_MS - elapsed) / FADE_STEP_MS;
        if (elapsed >= FADE_STEP_MS) vol = 0;
        PlayerSetVolumeSilent(&a->player, vol);
        if (elapsed >= FADE_STEP_MS)
        {
            int idx = a->fadePendingIdx;
            int record = a->fadePendingRecord;
            if (idx < 0 || idx >= a->pl.count) { FadeReset(a); return; }
            a->fadePendingIdx = -1;
            PlayerStop(&a->player);
            a->fadeStage = FADE_NEXT;
            PlayIndex(a, idx, record);
        }
        return;
    }
    if (a->fadeStage == FADE_IN)
    {
        int target = a->player.volume;
        vol = target * elapsed / FADE_STEP_MS;
        if (elapsed >= FADE_STEP_MS) vol = target;
        PlayerSetVolumeSilent(&a->player, vol);
        if (elapsed >= FADE_STEP_MS) a->fadeStage = FADE_IDLE;
    }
}

/* ---- 洗牌队列：随机模式一轮内不重复，播完重新洗牌 ------------------ */
void ShuffleClear(App *a)
{
    if (a->shuffle != NULL) MemFree(a->shuffle);
    a->shuffle = NULL;
    a->shuffleCount = 0;
    a->shufflePos = 0;
}

/* 生成 0..count-1 的随机排列 */
static void ShuffleReset(App *a)
{
    int n = a->pl.count, i, j, t;

    ShuffleClear(a);
    if (n <= 0) return;
    a->shuffle = (int *)MemAlloc(n * (int)sizeof(int));
    if (a->shuffle == NULL) return;
    /* 用启动时刻与进程 ID 给 LCG 播种：否则固定种子导致每次打开程序
       洗牌序列完全一样，表现为"随机模式总在播同一批、顺序雷同"。 */
    s_randSeed ^= GetTickCount() ^ GetCurrentProcessId();
    for (i = 0; i < n; i++) a->shuffle[i] = i;
    for (i = n - 1; i > 0; i--)
    {
        s_randSeed = s_randSeed * 1103515245u + 12345u;
        j = (int)((s_randSeed >> 16) % (DWORD)(i + 1));
        t = a->shuffle[i]; a->shuffle[i] = a->shuffle[j]; a->shuffle[j] = t;
    }
    a->shuffleCount = n;
    a->shufflePos = 0;
}

/* 取洗牌队列下一首；一轮取完自动重新洗牌。避免与当前曲目相同。 */
static int RandomIndex(App *a)
{
    int idx;
    if (a->pl.count <= 0) return -1;
    if (a->shuffle == NULL || a->shufflePos >= a->shuffleCount)
        ShuffleReset(a);
    if (a->shuffle == NULL || a->shuffleCount <= 0) return -1;
    idx = a->shuffle[a->shufflePos++];
    /* 与当前曲目相同则再取一首（若还有） */
    if (a->shuffleCount > 1 && idx == a->sel && a->shufflePos < a->shuffleCount)
        idx = a->shuffle[a->shufflePos++];
    return idx;
}

/* ---- 下一首临时队列：只在前进切歌时消费，不改变播放模式 ---- */
void QueueClear(App *a)
{
    a->nextQCount = 0;
}

void QueueToggle(App *a, int idx)
{
    WCHAR msg[64];
    int i, j;
    if (idx < 0 || idx >= a->pl.count) return;
    for (i = 0; i < a->nextQCount; i++)
    {
        if (a->nextQ[i] != idx) continue;
        for (j = i; j < a->nextQCount - 1; j++) a->nextQ[j] = a->nextQ[j + 1];
        a->nextQCount--;
        SetMsg(a, UI(QUEUE_REMOVED));
        return;
    }
    if (a->nextQCount >= NEXT_Q_MAX)
    {
        SetMsg(a, UI(QUEUE_FULL));
        return;
    }
    a->nextQ[a->nextQCount++] = idx;
    WcsCpy(msg, UI(QUEUE_ADDED));
    IntToW(a->nextQCount, msg + WcsLen(msg));
    WcsCatCh(msg, L')');
    SetMsg(a, msg);
}

static int QueuePop(App *a)
{
    int idx, i;
    if (a->nextQCount <= 0) return -1;
    idx = a->nextQ[0];
    for (i = 1; i < a->nextQCount; i++) a->nextQ[i - 1] = a->nextQ[i];
    a->nextQCount--;
    return idx;
}

void AutoNext(App *a)
{
    int n = a->pl.count;
    int idx;
    if (n <= 0) return;
    idx = QueuePop(a);
    if (idx >= 0)
    {

        RequestPlay(a, idx, 1);    /* 显式排队优先于播放模式 */
        return;
    }
    switch (a->mode)
    {
    case MODE_SING:
        PlayerStop(&a->player);
        SetMsg(a, UI(PLAY_END));
        break;
    case MODE_SILP:
        PlayerSeek(&a->player, 0);
        PlayerPlay(&a->player);
        a->playTick = GetTickCount();
        break;
    case MODE_MULT:
        if (a->sel < n - 1) RequestPlay(a, a->sel + 1, 1);
        else { PlayerStop(&a->player); SetMsg(a, UI(LIST_END)); }
        break;
    case MODE_MULP:
        RequestPlay(a, (a->sel + 1) % n, 1);
        break;
    case MODE_RAND:
        idx = RandomIndex(a);            /* 自然结束也记入历史 */
        if (idx >= 0) RequestPlay(a, idx, 1);
        break;
    default:
        break;
    }
}

/* 手动切歌按模式语义取索引；返回 -1 表示应停止（顺序模式到边界） */
static int NextIndexByMode(App *a)
{
    int n = a->pl.count;
    /* MODE_RAND 由 SkipByMode 单独按播放历史处理 */
    if (n <= 0) return -1;
    switch (a->mode)
    {
    case MODE_MULT:                 /* 顺序：最后一首就停 */
        return (a->sel < n - 1) ? a->sel + 1 : -1;
    case MODE_MULP:                 /* 循环全部 */
        return (a->sel + 1) % n;
    case MODE_SING:                 /* 单曲 / 单曲循环：手动切歌仍按顺序 */
    case MODE_SILP:
    default:
        return (a->sel + 1) % n;
    }
}

static int PrevIndexByMode(App *a)
{
    int n = a->pl.count;
    if (n <= 0) return -1;
    switch (a->mode)
    {
    case MODE_MULT:                 /* 顺序：第一首就停 */
        return (a->sel > 0) ? a->sel - 1 : -1;
    case MODE_SING:
    case MODE_SILP:
    case MODE_MULP:
    default:
        return (a->sel - 1 + n) % n;
    }
}

/* 按当前模式切歌：随机模式走播放历史，其余模式按列表顺序 */
void SkipByMode(App *a, int next)
{
    int idx;

    if (next)
    {
        idx = QueuePop(a);
        if (idx >= 0)
        {

            RequestPlay(a, idx, 1);   /* 显式排队优先于历史/模式 */
            return;
        }
    }
    if (a->mode == MODE_RAND)
    {
        if (next)
        {
            idx = HistNext(a);              /* 已听过的下一曲 */
            if (idx >= 0)
            {

                RequestPlay(a, idx, 0);
                return;
            }
            idx = RandomIndex(a);           /* 没有未来：生成新随机曲并记录 */
            if (idx >= 0) RequestPlay(a, idx, 1);
            return;
        }
        idx = HistPrev(a);                  /* 真正听过的上一曲 */
        if (idx >= 0)
        {

            RequestPlay(a, idx, 0);
            return;
        }
        SetMsg(a, UI(HIST_FIRST));
        return;
    }

    idx = next ? NextIndexByMode(a) : PrevIndexByMode(a);
    if (idx < 0)
    {
        PlayerStop(&a->player);
        SetMsg(a, UI(LIST_BOUNDARY));
        return;
    }

    RequestPlay(a, idx, 1);
}


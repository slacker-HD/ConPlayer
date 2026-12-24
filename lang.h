#ifndef LANG_H
#define LANG_H

#include "base.h"

/* 每个用户可见字符串一条：第一列简体中文，第二列英文。
   歌词元信息识别关键词（词：/曲：/作词 等）不在此列——那是匹配歌词文件内容的固定标记。 */
#define LANG_LIST(X) \
    X(MODE_SINGLE,        L"单曲", L"Single") \
    X(MODE_SINGLE_LOOP,   L"单曲循环", L"Repeat One") \
    X(MODE_SEQ,           L"顺序", L"Sequential") \
    X(MODE_LOOP_ALL,      L"循环全部", L"Repeat All") \
    X(MODE_RANDOM,        L"随机", L"Random") \
    X(NO_TRACK_DEL_LRC,   L"没有可删除歌词的曲目", L"No track with lyrics to delete") \
    X(NO_LRC_FILE,        L"未找到该曲目的歌词文件", L"No lyric file found for this track") \
    X(DLG_DEL_TITLE,      L" 删除歌词文件 - 确认", L" Delete lyrics - Confirm") \
    X(DLG_DEL_HINT,       L" Y/Enter 确认删除   Esc 取消", L" Y/Enter confirm   Esc cancel") \
    X(DEL_CANCELLED,      L"已取消删除歌词", L"Lyric deletion cancelled") \
    X(DEL_DONE,           L"已删除歌词 ", L"Deleted lyrics for ") \
    X(DEL_FAIL_PART,      L" 个，失败 ", L" track(s), failed ") \
    X(DEL_ITEM,           L" 个", L" file(s)") \
    X(DEL_FILES,          L" 个文件", L" file(s)") \
    X(CANNOT_OPEN,        L"无法打开文件", L"Cannot open file") \
    X(PLAYING,            L"播放: ", L"Playing: ") \
    X(QUEUE_REMOVED,      L"已从下一首队列移除", L"Removed from next queue") \
    X(QUEUE_FULL,         L"下一首队列已满", L"Next queue is full") \
    X(QUEUE_ADDED,        L"已加入下一首队列 (", L"Added to next queue (") \
    X(PLAY_END,           L"播放结束", L"Playback finished") \
    X(LIST_END,           L"列表结束", L"End of list") \
    X(HIST_FIRST,         L"已经是播放历史的第一首", L"Already the first in history") \
    X(LIST_BOUNDARY,      L"列表边界，已停止", L"List boundary, stopped") \
    X(FAV_REMOVED,        L"已取消收藏", L"Removed from favorites") \
    X(FAV_ADDED,          L"已收藏", L"Added to favorites") \
    X(RESUMED,            L"已恢复上次播放位置", L"Resumed last playback position") \
    X(RESUMED_PAUSED,     L"已载入上次曲目，按空格播放", L"Loaded last track, press Space to play") \
    X(VIEW_ALLOC_FAIL,    L"过滤视图分配失败", L"Failed to allocate filter view") \
    X(NOT_PLAYING,        L"(未播放)", L"(Not playing)") \
    X(QUIT_NARROW,        L" Q 退出 ", L" Q Quit ") \
    X(APP_TITLE,          L" ConPlayer", L" ConPlayer") \
    X(TAG_TRACK,          L"[曲目]", L"[Track]") \
    X(TAG_PREV,           L"[上一首]", L"[Prev]") \
    X(TAG_PLAY,           L"[播放]", L"[Play]") \
    X(TAG_PAUSE,          L"[暂停]", L"[Pause]") \
    X(TAG_NEXT,           L"[下一首]", L"[Next]") \
    X(TAG_VOL_MUTE,       L"[音量 静音]", L"[Vol Mute]") \
    X(TAG_VOL,            L"[音量 ", L"[Vol ") \
    X(TAG_MODE,           L"[模式 ", L"[Mode ") \
    X(TAG_AUTOPLAY,       L"[自动播放 ", L"[Autoplay ") \
    X(TAG_FADE,           L"[淡入淡出 ", L"[Fade ") \
    X(TAG_ON,             L"开]", L"On]") \
    X(TAG_OFF,            L"关]", L"Off]") \
    X(TAG_SLEEP,          L"[睡眠模式 ", L"[Sleep ") \
    X(SLEEP_OFF,          L"关", L"Off") \
    X(TAG_VIEW,           L"[视图 ", L"[View ") \
    X(VIEW_FAV_TAG,       L"收藏]", L"Fav]") \
    X(VIEW_RECENT_TAG,    L"最近]", L"Recent]") \
    X(VIEW_ALL_TAG,       L"全部]", L"All]") \
    X(PLAYLIST_HEAD,      L" 播放列表 (", L" Playlist (") \
    X(VIEW_FAV_HEAD,      L" [收藏]", L" [Fav]") \
    X(VIEW_RECENT_HEAD,   L" [最近]", L" [Recent]") \
    X(SEARCH_INPUT,       L" [搜索> ", L" [Search> ") \
    X(SEARCH_COLON,       L" [搜索: ", L" [Search: ") \
    X(LYRICS_HEAD,        L" 歌词 ", L" Lyrics ") \
    X(META_HEAD,          L" 曲目信息 ", L" Track Info ") \
    X(NO_FAV,             L" 暂无收藏，按 F 收藏当前曲目", L" No favorites, press F to add current track") \
    X(NO_RECENT,          L" 暂无最近播放", L" No recent plays") \
    X(NO_MATCH,           L" 无匹配，Esc 清除", L" No match, Esc to clear") \
    X(ADD_DIR_HINT,       L" 按 G 添加音乐目录", L" Press G to add music folder") \
    X(NO_LRC_HINT,        L" 未找到歌词，按 R 设置歌词目录", L" No lyrics, press R to set lyric folder") \
    X(NO_LRC_DOWNLOAD,    L" 未找到歌词，按 L 搜索下载", L" No lyrics, press L to search & download") \
    X(SEARCH_TAG,         L"[搜索] ", L"[Search] ") \
    X(SEARCH_EDIT_HINT,   L"_  Enter 确认  Esc 清除", L"_  Enter confirm  Esc clear") \
    X(BAR1_FULL,          L"[空格]播放暂停 [,.]切歌 [↑↓]选曲 [←→]快进退 [+-]音量 [D]模式 [W]歌词/信息 [H]帮助 [Q]退出", L"[Space]Play/Pause [,.]Skip [Up/Dn]Select [Lt/Rt]Seek [+-]Vol [D]Mode [W]Lyrics/Info [H]Help [Q]Quit") \
    X(BAR1_MID,           L"[空格]播放暂停 [,.]切歌 [↑↓]选曲 [+-]音量 [D]模式 [W]歌词/信息 [H]帮助 [Q]退出", L"[Space]Play/Pause [,.]Skip [Up/Dn]Select [+-]Vol [D]Mode [W]Lyrics/Info [H]Help [Q]Quit") \
    X(BAR1_SMALL,         L"[空格]播放暂停 [↑↓]选曲 [+-]音量 [W]歌词/信息 [H]帮助 [Q]退出", L"[Space]Play/Pause [Up/Dn]Select [+-]Vol [W]Lyrics/Info [H]Help [Q]Quit") \
    X(BAR1_MIN,           L"[空格]播放暂停 [H]帮助 [Q]退出", L"[Space]Play/Pause [H]Help [Q]Quit") \
    X(HELP_TITLE,         L" 快捷键说明 ", L" Keyboard Shortcuts ") \
    X(HELP_HINT,          L" ↑↓/滚轮 滚动 · PgUp/PgDn 翻页 · Esc/Q/H 返回 ", L" Up/Dn/Wheel scroll · PgUp/PgDn page · Esc/Q/H back ") \
    X(SLEEP_TIMEOUT,      L"睡眠模式时间到，已停止播放", L"Sleep timer expired, playback stopped") \
    X(TRACKS,             L" 首", L" tracks") \
    X(SCANNED,            L"已扫描 ", L"Scanned ") \
    X(RESCANNED,          L"已按上次目录重新扫描：", L"Rescanned last folder: ") \
    X(ADD_DIR_PROMPT,     L"添加目录: ", L"Add folder: ") \
    X(DIR_NOT_EXIST,      L"目录不存在", L"Folder does not exist") \
    X(ADDED,              L"已添加 ", L"Added ") \
    X(LIST_CLEARED,       L"列表已清空，按 G 添加目录", L"List cleared, press G to add folder") \
    X(LRC_PREVIEW_TITLE,  L" 候选歌词 - 选择后确认保存", L" Lyric candidates - select to save") \
    X(LRC_PREVIEW_HINT,   L" ↑↓/滚轮/数字 切换   Enter 保存选中   Esc 取消", L" Up/Dn/Wheel/Num switch   Enter save   Esc cancel") \
    X(ABOUT_TITLE,        L" 关于 ConPlayer", L" About ConPlayer") \
    X(ABOUT_DESC,         L"Win32 终端音乐播放器", L"Win32 console music player") \
    X(ABOUT_HOME,         L" 主页: ", L" Homepage: ") \
    X(ABOUT_HINT,         L" 点击主页或按 O 打开 · 其它键返回", L" Click link or press O to open · Any other key returns") \
    X(HOME_OPENED,        L"已在浏览器中打开主页", L"Homepage opened in browser") \
    X(EXPORT_EMPTY,       L"列表为空，无法导出", L"List is empty, nothing to export") \
    X(EXPORT_FAIL,        L"导出失败：无法写文件", L"Export failed: cannot write file") \
    X(EXPORT_PROMPT,      L"导出 M3U 歌单路径: ", L"Export M3U playlist path: ") \
    X(EXPORTED,           L"已导出 ", L"Exported ") \
    X(EXPORT_SUFFIX,      L" 首", L" tracks") \
    X(IMPORT_PROMPT,      L"导入 M3U 歌单路径: ", L"Import M3U playlist path: ") \
    X(IMPORT_FAIL,        L"导入失败：无法读取播放列表", L"Import failed: cannot read playlist") \
    X(IMPORT_NONE,        L"播放列表里没有可导入的本地曲目", L"No local tracks found in playlist") \
    X(IMPORT_PREFIX,      L"已导入 ", L"Imported ") \
    X(IMPORT_SUFFIX,      L" 首曲目", L" tracks") \
    X(SEARCH_CLEARED,     L"已清除搜索", L"Search cleared") \
    X(SEARCH_APPLIED,     L"搜索已应用，Esc 可清除", L"Search applied, Esc to clear") \
    X(SLEEP_CANCELLED,    L"已取消睡眠模式", L"Sleep timer cancelled") \
    X(SLEEP_PROMPT,       L"睡眠模式分钟数(1-600): ", L"Sleep timer minutes (1-600): ") \
    X(SLEEP_RANGE,        L"分钟数须在 1-600 之间", L"Minutes must be between 1 and 600") \
    X(SLEEP_SET,          L"已设置睡眠模式 ", L"Sleep timer set to ") \
    X(SLEEP_MIN,          L" 分钟", L" minutes") \
    X(AUTOPLAY_ON,        L"已开启自动播放", L"Autoplay enabled") \
    X(AUTOPLAY_OFF,       L"已关闭自动播放（曲目仍会自动载入）", L"Autoplay disabled (track still loads)") \
    X(FADE_ON_MSG,        L"已开启淡入淡出", L"Fade in/out enabled") \
    X(FADE_OFF_MSG,       L"已关闭淡入淡出", L"Fade in/out disabled") \
    X(META_TITLE,         L"标题", L"Title") \
    X(META_ARTIST,        L"歌手", L"Artist") \
    X(META_ALBUM,         L"专辑", L"Album") \
    X(META_YEAR,          L"年份", L"Year") \
    X(META_GENRE,         L"流派", L"Genre") \
    X(META_TRACK,         L"音轨", L"Track") \
    X(META_UNKNOWN,       L"未知", L"Unknown") \
    X(META_EMPTY,         L"当前没有曲目信息", L"No track information") \
    X(META_SHOW,          L"显示曲目信息", L"Showing track info") \
    X(META_HIDE,          L"显示歌词", L"Showing lyrics") \
    X(WIKI_QUERYING,      L"正在查询歌手资料...", L"Fetching artist info...") \
    X(WIKI_FAIL,          L"未找到该歌手的百科资料", L"No wiki info found for this artist") \
    X(WIKI_NO_ARTIST,     L"没有歌手信息，无法查询", L"No artist info to look up") \
    X(WIKI_BIRTH,         L"生日", L"Born") \
    X(WIKI_FROM,          L"出生地", L"Origin") \
    X(WIKI_SIGN,          L"星座", L"Zodiac") \
    X(WIKI_COUNTRY,       L"国家", L"Country") \
    X(WIKI_ALIAS,         L"别名", L"Alias") \
    X(WIKI_SIMILAR,       L"相似歌手", L"Similar") \
    X(LRCDIR_PROMPT,      L"歌词目录: ", L"Lyric folder: ") \
    X(LRCDIR_SAVED,       L"歌词目录已更新并保存", L"Lyric folder updated and saved") \
    X(LRC_SEARCHING,      L"正在搜索歌词...", L"Searching for lyrics...") \
    X(LRC_NO_TRACK,       L"没有可查找歌词的曲目", L"No track to search lyrics for") \
    X(LRC_CANT_START,     L"无法开始搜索歌词", L"Cannot start lyric search") \
    X(LRC_SEARCH_WAIT,    L"正在搜索歌词，找到后会显示预览...", L"Searching lyrics, preview will show when found...") \
    X(SELECT_TRACK,       L"请先选中曲目", L"Please select a track first") \
    X(VIEW_ALL,           L"已显示全部曲目", L"Showing all tracks") \
    X(VIEW_ONLY_FAV,      L"只看收藏", L"Favorites only") \
    X(VIEW_RECENT,        L"最近播放", L"Recently played") \
    X(SEARCH_TIP,         L"输入关键词即时过滤，Enter 确认，Esc 清除", L"Type to filter, Enter confirm, Esc clear") \
    X(NO_CURRENT,         L"当前没有正在播放的曲目", L"No track is currently playing") \
    X(NOT_IN_LIST,        L"当前曲目不在列表中", L"Current track is not in the list") \
    X(LOCATED,            L"已定位到当前播放曲目", L"Located current playing track") \
    X(JUMP_TO,            L"跳转到 ", L"Jump to ") \
    X(DRAG_SEP,           L"拖动分隔线调整宽度，松开保存", L"Drag divider to resize, release to save") \
    X(SPLIT_SAVED,        L"分栏宽度已保存", L"Split width saved") \
    X(DEBUG_EXIT,         L"\r\n[调试] 程序已退出，按任意键关闭窗口...\r\n", L"\r\n[Debug] Program exited, press any key to close...\r\n") \
    X(DL_NO_META,         L"无法从文件名识别歌曲信息", L"Cannot identify song info from filename") \
    X(DL_ENCODE_FAIL,     L"查询编码失败", L"Query encoding failed") \
    X(DL_SEARCH_FAIL,     L"搜索请求失败", L"Search request failed") \
    X(DL_NO_MATCH,        L"没有找到匹配的歌曲", L"No matching song found") \
    X(DL_NO_LRC,          L"这些候选都没有可用歌词", L"None of the candidates has lyrics") \
    X(DL_FOUND,           L"已找到 ", L"Found ") \
    X(DL_FOUND_SUFFIX,    L" 条候选歌词，按 ↑↓ 选择", L" lyric candidates, use Up/Dn to select") \
    X(DL_CANT_THREAD,     L"无法启动搜索线程", L"Cannot start search thread") \
    X(DL_SAVED,           L"歌词已保存: ", L"Lyrics saved: ") \
    X(DL_SAVE_FAIL,       L"歌词保存失败", L"Failed to save lyrics") \
    X(DL_CANCELLED,       L"已取消歌词下载", L"Lyric download cancelled") \
    X(SRC_ORIGINAL,       L"原文", L"Original") \
    X(SRC_TRANSLATION,    L"翻译", L"Translation") \
    X(SRC_KARAOKE,        L"逐字", L"Karaoke") \
    X(LRC_OFFSET,         L"[歌词偏移 ", L"[LrcOffset ") \
    X(STAT_PLAYS,         L"播放次数", L"Plays") \
    X(STAT_LAST,          L"上次播放", L"Last played") \
    X(STATS_TITLE,        L" 播放统计（按次数排序） ", L" Playback Stats (by plays) ") \
    X(STATS_EMPTY,        L"暂无播放统计", L"No playback stats yet") \
    X(STATS_HINT,         L"↑↓/滚轮 翻页，Esc/K 关闭", L"Up/Dn/wheel scroll, Esc/K close")

/* 帮助框快捷键条目：键名与说明各一份中英，布局时按当前语言取 */
#define HELP_LIST(X) \
    X(L"空格 / P",     L"Space / P",     L"播放 / 暂停",        L"Play / Pause") \
    X(L"Enter",        L"Enter",         L"播放选中曲目",        L"Play selected track") \
    X(L", / .",        L", / .",         L"上一曲 / 下一曲（按模式）", L"Prev / Next (by mode)") \
    X(L"S",            L"S",             L"停止",               L"Stop") \
    X(L"← / →",        L"Lt / Rt",       L"快退 / 快进 5 秒",    L"Seek -5 / +5 seconds") \
    X(L"+ / -",        L"+ / -",         L"音量加 / 减",         L"Volume up / down") \
    X(L"M",            L"M",             L"静音开关",            L"Toggle mute") \
    X(L"B",            L"B",             L"淡入淡出开关",        L"Toggle fade in/out") \
    X(L"↑ / ↓",        L"Up / Dn",       L"逐首选曲",            L"Select previous / next") \
    X(L"PgUp / PgDn",  L"PgUp / PgDn",   L"列表翻页 ±8 首",      L"Page list +/-8 tracks") \
    X(L"Home / End",   L"Home / End",    L"列表首曲 / 末曲",      L"First / last track") \
    X(L"J",            L"J",             L"定位当前播放曲目",     L"Locate current track") \
    X(L"/",            L"/",             L"列表即时搜索",        L"Instant list search") \
    X(L"F",            L"F",             L"收藏 / 取消",         L"Add / remove favorite") \
    X(L"V",            L"V",             L"只看收藏",            L"Favorites only") \
    X(L"N",            L"N",             L"最近播放",            L"Recently played") \
    X(L"U",            L"U",             L"下一首播放队列",       L"Next-track queue") \
    X(L"G",            L"G",             L"添加音乐目录",         L"Add music folder") \
    X(L"C",            L"C",             L"清空播放列表",         L"Clear playlist") \
    X(L"E",            L"E",             L"导出 M3U 歌单",       L"Export M3U playlist") \
    X(L"O / Shift+O",  L"O / Shift+O",    L"导入 M3U 歌单 替换 / 追加", L"Import M3U playlist replace / append") \
    X(L"[ / ]",        L"[ / ]",         L"调整分栏宽度",         L"Adjust split width") \
    X(L"W",            L"W",             L"歌词 / 曲目信息切换",   L"Toggle lyrics / track info") \
    X(L"L",            L"L",             L"查找歌词（多候选预览）", L"Search lyrics (preview candidates)") \
    X(L"X",            L"X",             L"删除当前歌词",         L"Delete current lyrics") \
    X(L"R",            L"R",             L"设置歌词目录",         L"Set lyric folder") \
    X(L"< / >",        L"< / >",         L"歌词偏移 ±500ms",     L"Lyrics offset +/-500ms") \
    X(L"Shift+PgUp/Dn", L"Shift+PgUp/Dn", L"信息页简介翻页",       L"Scroll bio in info view") \
    X(L"Shift+Home/End",L"Shift+Home/End",L"信息页简介顶 / 底",    L"Bio top / bottom in info view") \
    X(L"D",            L"D",             L"切换播放模式",         L"Change play mode") \
    X(L"Y",            L"Y",             L"自动播放开关",         L"Toggle autoplay") \
    X(L"T",            L"T",             L"睡眠定时（分钟）",      L"Sleep timer (minutes)") \
    X(L"I",            L"I",             L"切换界面语言",         L"Switch UI language") \
    X(L"A",            L"A",             L"关于",                L"About") \
    X(L"H",            L"H",             L"帮助",                L"Help") \
    X(L"K",            L"K",             L"播放统计",           L"Playback stats") \
    X(L"Q",            L"Q",             L"退出",                L"Quit") \
    X(L"信息行标签",    L"Info tags",     L"点击切换，音量标签滚轮调音量", L"Click to toggle, wheel on volume to adjust") \
    X(L"播放列表",      L"Playlist",      L"单击选中，双击播放，滚轮选曲", L"Click select, dbl-click play, wheel select") \
    X(L"信息区滚轮",    L"Info wheel",    L"滚动百科简介",         L"Scroll artist bio") \
    X(L"进度条",        L"Progress",      L"点击跳转",            L"Click to seek") \
    X(L"分隔线",        L"Splitter",      L"拖动调整宽度",         L"Drag to resize")

typedef struct { const WCHAR *keyZh, *keyEn, *descZh, *descEn; } HelpEntry;
const HelpEntry *HelpEntries(int *count);

#define LANG_ENUM(id, zh, en) LANG_##id,
enum { LANG_LIST(LANG_ENUM) LANG_TOTAL };
#undef LANG_ENUM

const WCHAR *LangText(int id);
void Lang_Set(int lang);       /* 0=简体中文 1=英文 */
int  Lang_Get(void);
#define UI(id) LangText(LANG_##id)

#endif

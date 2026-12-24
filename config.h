#ifndef CONFIG_H
#define CONFIG_H

#include "base.h"

/* 播放模式（持久化到 conplayer.ini） */
#define MODE_SING 0   /* 单曲 */
#define MODE_SILP 1   /* 单曲循环 */
#define MODE_MULT 2   /* 顺序 */
#define MODE_MULP 3   /* 循环全部 */
#define MODE_RAND 4   /* 随机 */

/* 跨会话保留的配置项，与 TUI/播放器状态解耦，便于独立读写与测试。
   配置文件为 EXE 同目录的 conplayer.ini（UTF-16LE + BOM，可直接查看）；
   首次启动会自动读取旧版二进制 conplayer.cfg 并迁移到 INI。 */
typedef struct
{
    int mode;
    int volume;
    int splitPct;               /* 列表/歌词分隔线位置，百分比 10..90，默认 50 */
    int autoResume;             /* 载入上次曲目后是否立即播放，0=暂停 1=播放（默认播放） */
    int fade;                   /* 切歌淡出/淡入开关：0=关闭 1=开启（默认关闭） */
    int lang;                   /* 界面语言：0=简体中文 1=英文 */
    int infoView;               /* 右侧面板：0=歌词 1=曲目信息 */
    WCHAR musicDir[MAX_PATH];
    WCHAR lrcDir[MAX_PATH];
    WCHAR m3uFile[MAX_PATH];    /* 启动时导入的 M3U/M3U8 播放列表 */
    int m3uMode;                /* 0=追加到音乐库 1=替换播放列表 */
} Config;

void Config_Init(Config *cfg);               /* 填默认值 */
void Config_Load(Config *cfg);               /* 读 conplayer.ini；缺失时迁移旧 cfg；损坏则保留默认值 */
void Config_Save(const Config *cfg);         /* 原子写入 conplayer.ini */

#endif

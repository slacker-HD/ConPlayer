/* 中英双语界面文案表。 */
#include "lang.h"

#define LANG_STR(id, zh, en) zh,
static const WCHAR *const s_zh[LANG_TOTAL] = { LANG_LIST(LANG_STR) };
#undef LANG_STR

#define LANG_STR(id, zh, en) en,
static const WCHAR *const s_en[LANG_TOTAL] = { LANG_LIST(LANG_STR) };
#undef LANG_STR

#define HELP_ROW(kzh, ken, dzh, den) { kzh, ken, dzh, den },
static const HelpEntry s_help[] = { HELP_LIST(HELP_ROW) };
#undef HELP_ROW

const HelpEntry *HelpEntries(int *count)
{
    if (count) *count = (int)(sizeof(s_help) / sizeof(s_help[0]));
    return s_help;
}

static int s_lang = 0;

const WCHAR *LangText(int id)
{
    if (id < 0 || id >= LANG_TOTAL) return s_zh[0];
    return s_lang == 1 ? s_en[id] : s_zh[id];
}

void Lang_Set(int lang)
{
    s_lang = (lang == 1) ? 1 : 0;
}

int Lang_Get(void)
{
    return s_lang;
}

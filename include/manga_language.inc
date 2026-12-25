// UI translation adapter. The table lives in include/manga_translations.h.
// `english` stays as a boolean for existing callers; uiLang is the real state.
static Lang uiLang=Lang::Es;
static bool english=false;
static void setUiLang(Lang lang){uiLang=lang;english=(lang==Lang::En);}
static string tr(const string &s){return locale::Translate(uiLang,s);}

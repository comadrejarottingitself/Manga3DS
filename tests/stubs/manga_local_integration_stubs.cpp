// The offline parser integration exercises the actual local CBZ/DjVu code.
// Online HTTPS is exercised separately by AUDIT23; do not mock it as success.
#include "manga_online.h"
#include "manga_locale.h"
namespace m3 { locale::Lang UiLanguage(){return locale::Lang::En;} }
namespace manga_online {
Connection::~Connection(){}
bool IsVirtual(const std::string&p){return p.compare(0,14,"manga-online:/")==0;}
bool CachedPage(const CbzPageEntry&){return false;}
bool ReadShared(const CbzPageEntry&,SharedBytes*out,size_t,const std::atomic<bool>*,Connection*){if(out)out->reset();return false;}
}

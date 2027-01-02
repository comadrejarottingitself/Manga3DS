#include "manga_settings_menu.h"
#include "manga_translations.h"
#include "manga_type.h"
#include "visual/nocturne_reference_fonts.h"
#include <cassert>
#include <cstdio>
#include <set>
using namespace manga_settings_menu;
using namespace m3::locale;
using namespace std;
namespace F=nocturne_reference_fonts;
static int width(const string&s,const ink::Font&f){
 int w=0;for(size_t i=0;i<s.size();){unsigned b=(unsigned char)s[i++],cp=b;if(b>=128){cp=b<224?b&31:b&15;int n=b<224?1:2;while(n--){assert(i<s.size());cp=(cp<<6)|((unsigned char)s[i++]&63);}}int g=ink::glyphIndex(cp);assert(g>=0&&g<216);if(cp>=128)assert(g!=ink::glyphIndex('?'));w+=f.advance[g];}return w;
}
static void fits(const string&s,const ink::Font&f,int limit){int w=width(s,f);if(w>limit)fprintf(stderr,"width %d>%d: %s\n",w,limit,s.c_str());assert(w<=limit);}
int main(){
 const Setting roots[]={Setting::ReadingGroup,Setting::InterfaceGroup,Setting::ContentGroup,Setting::SystemGroup,Setting::Exit};
 const Setting leaves[]={Setting::Rotation,Setting::Direction,Setting::Immersive,Setting::Controls,Setting::Quality,Setting::Sharp,Setting::Engine,Setting::Motion,Setting::Theme,Setting::Model,Setting::Provider,Setting::ContentLanguage,Setting::Language,Setting::Update,Setting::Diagnostics,Setting::SessionReport,Setting::Logs,Setting::Tutorial,Setting::Licenses};
 const Page pages[]={Page::Reading,Page::Interface,Page::Content,Page::System};
 const int expected[]={7,3,3,6};
 set<Setting> all;for(auto a:roots){assert(GroupOf(a)==Page::Root);assert(all.insert(a).second);}
 for(auto a:leaves){assert(GroupOf(a)!=Page::Root);assert(all.insert(a).second);assert(Target(a)==Page::Root);}
 assert(all.size()==24);assert(Target(Setting::Exit)==Page::Root);
 State s;int pos=3;assert(s.IsRoot()&&!s.Back(pos)&&pos==3);
 for(int i=0;i<4;i++){int count=0;for(auto a:leaves)if(GroupOf(a)==pages[i])++count;assert(count==expected[i]&&count<=7);assert(Target(roots[i])==pages[i]);pos=i;assert(s.Enter(roots[i],pos)&&pos==0&&s.page==pages[i]);pos=count-1;assert(!s.Enter(roots[i],pos)&&pos==count-1);assert(s.Back(pos)&&pos==i&&s.IsRoot());}
 pos=4;assert(!s.Enter(Setting::Exit,pos)&&pos==4);
 assert(GroupOf(Setting::Engine)==Page::Reading); // only conditional row can disappear
 assert(BackHit(279,5)&&BackHit(319,31)&&!BackHit(263,5)&&!BackHit(279,32)&&!BackHit(320,5));
 assert(AvailableUiLanguages().size()==6);
 for(auto lang:AvailableUiLanguages()){
  const char*keys[]={Label(Page::Root),Label(Page::Reading),Label(Page::Interface),Label(Page::Content),Label(Page::System),"Salir de Manga3DS"};
  for(int i=0;i<6;++i){const string x=Translate(lang,keys[i]);assert(!x.empty());assert(TranslateCStrIndex(keys[i])>=0);fits(x,F::ui11,258);if(i<5)fits(x,F::section26,246);}
  for(auto k:{"A Abrir   B Inicio   START Salir","A Cambiar   B Volver","A Elegir / B Volver","A Seleccionar / B Volver"}){assert(TranslateCStrIndex(k)>=0);fits(Translate(lang,k),F::tiny9,296);}
  for(auto k:{"Buscar actualizaciones","Descargar CIA (FBI)","Descargar 3DSX (manual)","Descargar","Cancelar"}){assert(TranslateCStrIndex(k)>=0);fits(Translate(lang,k),F::ui11,258);}
  for(auto k:{"Comprobando actualizacion","Ya tienes la ultima version","Error de red al actualizar","Actualizacion no verificada","Error al guardar actualizacion","El archivo de actualizacion ya existe","Actualizacion disponible","Confirmar descarga","Preparando actualizacion","Actualizacion verificada","Instala el CIA con FBI desde /cias","3DSX en /manga3ds-updates. Sustituye con la app cerrada"}){assert(TranslateCStrIndex(k)>=0);width(Translate(lang,k),F::ui11);}
  for(auto k:{"Idioma de interfaz","Idioma de lectura","Fuente","Vista previa","HUD de lectura","Oculto","Visible","Estadisticas","A Ver estadisticas","Informe de sesion","Datos guardados en la consola","Tiempo de lectura","Paginas leidas","Sesiones","Archivos completados","Ultimos 7 dias","Racha actual","Mejor racha","Hoy","dias","Total"}){assert(TranslateCStrIndex(k)>=0);fits(Translate(lang,k),F::ui11,258);}
  for(auto k:{"Memoria insuficiente para abrir el archivo","Cola danada","Recuperar copia","Se conservara el archivo danado","No se pudo recuperar la cola.","No se pudo leer la cola. Comprueba la SD."}){assert(TranslateCStrIndex(k)>=0);width(Translate(lang,k),F::ui11);}
  fits("Midnight Platform",F::ui11,241);
  fits(string("Manga3DS / ")+Translate(lang,"Vista previa"),F::ui11,241);
  for(auto k:{"Idioma de interfaz","Idioma de lectura","Fuente"})fits(Translate(lang,k),F::section26,360);
  for(auto choice:{"Español  (LeerCapítulo, InManga)","English  (MangaKatana, MangaPill)","Русский  (ReManga, MangaLib)"}){assert(Translate(lang,choice)==choice);fits(choice,F::ui11,264);}
  for(auto choice:{"Español","English","Русский","Français","Português (Brasil)","Italiano"}){assert(Translate(lang,choice)==choice);fits(choice,F::ui11,264);}
  for(auto k:{"Comprueba fecha y hora.","Comprueba la conexion Wi-Fi.","Prueba otra fuente.","Exporta el informe para revisar."}){assert(TranslateCStrIndex(k)>=0);fits(Translate(lang,k),F::ui11,288);}
  assert(TranslateCStrIndex("Reloj de la consola")>=0);fits(Translate(lang,"Reloj de la consola")+": 2027-01-01 09:00",F::ui11,288);
  for(auto k:{"No se pudo iniciar la busqueda.","Tiempo agotado al buscar.","Fallaron todas las fuentes.","Sin resultados en fuentes disponibles."}){assert(TranslateCStrIndex(k)>=0);width(Translate(lang,k),F::ui11);}
  // The six UI locales still share the independent three-language content policy.
  assert(IsContentLang(Lang::Es)&&IsContentLang(Lang::En)&&IsContentLang(Lang::Ru));
  assert(!IsContentLang(Lang::Fr)&&!IsContentLang(Lang::PtBr)&&!IsContentLang(Lang::It));
 }
 puts("PASS 5 root rows; 7/3/3/6 leaf options; direction, reader HUD and retained actions reachable exactly once, back/touch bounds, 6 UI locales/fonts and independent content languages");
}

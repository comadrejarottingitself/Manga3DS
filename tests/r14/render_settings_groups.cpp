// Real Nocturne renderer and framebuffer guards, no live content.
#define main original_render_main
#include "../r12/render_nocturne_v4.cpp"
#undef main
#include "manga_settings_menu.h"
int main(int argc,char**argv){
 assert(argc==2);using namespace m3;using namespace manga_settings_menu;
 const string out=argv[1];top.fill(0xa5);bottom.fill(0xa5);bottomConsole=false;nvMotionMode=3;tab=4;
 const Page pages[]={Page::Root,Page::Reading,Page::Interface,Page::Content,Page::System};
 for(auto lang:locale::AvailableUiLanguages()){
  uiLang=lang;
  // Match actual home controller composition, including translation of dynamic
  // preference values before the renderer's row-prefix lookup.
  const List rows[]={
   {"Lectura","Interfaz","Contenido","Sistema","Salir de Manga3DS"},
   {tr("Lectura / ")+tr("Normal"),tr("Controles personalizados"),tr("Calidad / ")+tr("Auto ")+"HD 800",tr("Nitidez / ")+tr("Suave"),tr("En linea / ")+tr("GPU Auto")},
   {tr("Animaciones")+" / "+tr("Automatica"),tr("Tema")+" / "+tr("Carmesí"),"Idioma de interfaz"},
   {"Fuente   /   "+tr("Automatica")+" (MangaKatana + MangaPill)","Idioma de lectura","Comprobar fuentes"},
   {"New Nintendo 3DS","Logs de prueba   /   OFF","Repetir tutorial","Licencias de terceros","Buscar actualizaciones"}
  };
  for(int i=0;i<5;++i){
   const string hint=i?"A Cambiar   B Volver":"A Abrir   B Inicio   START Salir";
   const string action=i?"A Cambiar":"A Abrir";
   const int p=i?int(rows[i].size()-1):0;
   fakeNow+=1000;nvBeginVisible();info("",rows[i][p],hint,action);Canvas b(GFX_BOTTOM);
   nvDrawMain(b,rows[i],p,0,{},0,false,"",tr(hint),i?Label(pages[i]):nullptr);nvFinishVisible();
   capture(out,string(locale::Code(lang))+"_"+to_string(i));
  }
 }
 guards();puts("PASS real framebuffer: root and four grouped pages, 6 UI languages, 30 top/bottom pairs");
}

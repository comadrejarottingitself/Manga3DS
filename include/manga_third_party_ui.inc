// Dedicated, convenient legal-notice entry. This intentionally keeps upstream
// credit visible here while the general HOME branding belongs to Manga3DS.
#include "visual/nocturne_legal_layout.h"
static std::string nvLegalSummary(){
 const std::string common="Copyright (C) 2007-2025 Ray Haleblian (dslibris).\n3DS port 2026: Rigle (Rodrigo Iglesias), 3dslibris.\nManga3DS modifications - comadreja.\nMuPDF - Artifex Software and contributors.\n\n";
 if(uiLang==Lang::Ru)return common+"Исходный код: GPL v2 или позднее. Совместное приложение: AGPL v3 или позднее.\nРаспространяется без гарантий. Вы можете распространять работу в соответствии с условиями лицензии.\nПолные тексты лицензий доступны в этом меню. Исходный код этой тестовой сборки поставляется отдельно.\nhttps://github.com/comadrejarottingitself/Manga3DS";
 if(uiLang==Lang::En)return common+"Inherited code: GNU GPL v2 or later. Combined application: GNU AGPL v3 or later.\nProvided without warranty. You may redistribute the work under the license terms.\nFull license texts and notices are available in this menu. Corresponding source for this private test build is supplied separately.\nhttps://github.com/comadrejarottingitself/Manga3DS";
 if(uiLang==Lang::Fr)return common+"Code hérité : GNU GPL v2 ou ultérieure. Application combinée : GNU AGPL v3 ou ultérieure.\nSans garantie. Redistribution autorisée selon les conditions de la licence.\nLes textes intégraux et avis sont disponibles dans ce menu. Le code source de cette version privée est fourni séparément.\nhttps://github.com/comadrejarottingitself/Manga3DS";
 if(uiLang==Lang::PtBr)return common+"Código herdado: GNU GPL v2 ou posterior. Aplicativo combinado: GNU AGPL v3 ou posterior.\nSem garantia. A redistribuição é permitida sob os termos da licença.\nOs textos completos e avisos estão neste menu. O código-fonte desta versão privada é fornecido separadamente.\nhttps://github.com/comadrejarottingitself/Manga3DS";
 if(uiLang==Lang::It)return common+"Codice ereditato: GNU GPL v2 o successiva. Applicazione combinata: GNU AGPL v3 o successiva.\nFornita senza garanzie. Puoi ridistribuirla alle condizioni della licenza.\nI testi completi e gli avvisi sono disponibili in questo menu. Il codice sorgente di questa versione privata è fornito separatamente.\nhttps://github.com/comadrejarottingitself/Manga3DS";
 return common+"Codigo heredado: GNU GPL v2 o posterior. Aplicacion combinada: GNU AGPL v3 o posterior.\nSe distribuye sin garantia. Se permite redistribuir la obra bajo los terminos de la licencia.\nLos textos completos y avisos estan disponibles en este menu. El codigo correspondiente a esta compilacion privada se entrega por separado.\nhttps://github.com/comadrejarottingitself/Manga3DS";
}
static bool nvLegalRead(const char *filename,std::string&out){
 // ROMFS files are packaged together with CIA AND 3DSX. Existing SD user data
 // is never read, modified or deleted here. Fallback only to supplied licenses.
 constexpr size_t Limit=192u*1024u;const std::string name=filename?filename:"";
 if(name.empty()||name.find('/')!=std::string::npos||name.find("..")!=std::string::npos)return false;
 const std::string bases[]={"romfs:/3ds/3dslibris/licenses/",paths::GetSdmcBase()+"/licenses/"};
 for(const auto &base:bases){
  FILE *fp=fopen((base+name).c_str(),"rb");if(!fp)continue;
  out.clear();char buf[2048];size_t n=0;bool ok=true;
  while((n=fread(buf,1,sizeof buf,fp))!=0){if(n>Limit-out.size()){ok=false;break;}out.append(buf,n);}
  ok=ok&&!ferror(fp)&&!out.empty();fclose(fp);if(ok)return true;
 }
 out.clear();return false;
}
static void nvLegalPage(const std::string &doc,const std::vector<std::string>&lines,int page){
 using namespace nocturne_legal;
 Canvas t(GFX_TOP),b(GFX_BOTTOM);if(!t.ready()||!b.ready())return;
 t.rect(0,0,400,240,nvInk);nvSystem(t);
 const NV::Point stripe[]={{0,36},{400,36},{400,47},{0,54}};NV::polygon(t,stripe,nvCar());
 t.type(12,37,tr("Licencias de terceros"),nvIvory,NFont::ui11,390);
 t.type(12,56,nvFit(doc,NFont::action13,375),nvIvory,NFont::action13,390);
 const int first=page*PageLines;
 for(int i=0;i<TopLines&&first+i<(int)lines.size();++i)t.type(12,76+i*13,lines[first+i],nvIvory,NFont::ui11,388);
 nvBase(b);nvHeader(b,tr("Licencias"),to_string(page+1)+" / "+to_string(pageCount(lines.size())),34);
 for(int i=0;i<BottomLines&&first+TopLines+i<(int)lines.size();++i)b.type(8,40+i*15,lines[first+TopLines+i],nvIvory,NFont::ui11,312);
 b.rect(8,195,304,1,nvCar());
 nvAngledButton(b,5,205,98,28,tr("L Anterior"),page>0,NFont::status10);
 nvAngledButton(b,111,205,98,28,tr("B Indice"),true,NFont::status10);
 nvAngledButton(b,217,205,98,28,tr("A Siguiente"),page+1<pageCount(lines.size()),NFont::status10);
}
static void nvLegalReadPage(const std::string &doc,const std::string&text){
 if(stop||!aptMainLoop()){stop=true;return;}
 const auto lines=nocturne_legal::wrap(text,300,[&](const std::string&s,size_t begin,size_t end){
  size_t p=begin;unsigned cp=Canvas::nextCodepoint(s,p);(void)end;return int(NFont::ui11.advance[Canvas::glyphIndex(cp)]);
 });
 int page=0, count=nocturne_legal::pageCount(lines.size());bool dirty=true;
 while(aptMainLoop()){
  if(dirty){nvLegalPage(doc,lines,page);gfxFlushBuffers();gfxSwapBuffers();dirty=false;}
  gspWaitForVBlank();if(!aptMainLoop()){stop=true;return;}hidScanInput();u32 k=hidKeysDown(),r=hidKeysDownRepeat()|k;
  if(k&(KEY_B|KEY_START))return;
  int delta=0;
  if(r&(KEY_RIGHT|KEY_R|KEY_DOWN)||k&KEY_A)delta=1;
  if(r&(KEY_LEFT|KEY_L|KEY_UP))delta=-1;
  if(k&KEY_TOUCH){touchPosition p;hidTouchRead(&p);if(p.py>=205){if(p.px<104)delta=-1;else if(p.px>=216)delta=1;else return;}}
  const int next=nocturne_legal::stepPage(page,delta,count);if(next!=page){page=next;dirty=true;}
 }
 stop=true;
}
static void nvShowThirdPartyLicenses(){
 struct Entry{const char* title;const char* file;};
 static const Entry docs[]={
  {"Copyright y licencias",""},{"Autores y atribucion","AUTHORS.md"},{"Avisos de terceros","THIRD_PARTY_NOTICES.md"},
  {"Licencia del proyecto","LICENSE.txt"},{"GNU AGPL 3.0+","AGPL-3.0-or-later.txt"},{"GNU GPL 2.0+","GPL-2.0-or-later.txt"},
  {"Ani3DS GPL 3.0","Ani3DS-GPL-3.txt"},{"manga-cli MIT","MANGA-CLI.txt"},
  {"MuPDF (AGPL)","MuPDF-COPYING.txt"},{"DjVuLibre GPL","DjVuLibre-COPYING.txt"},{"DjVuLibre copyright","DjVuLibre-COPYRIGHT.txt"},
  {"WebP","WebP-COPYING.txt"},{"AVIF","AVIF-LICENSE.txt"},{"libyuv","libyuv-LICENSE.txt"},{"AOM","AOM-LICENSE.txt"},
  {"Font licenses OFL 1.1","OFL-1.1.txt"},{"Font license Apache 2.0","Apache-2.0.txt"},{"Liberation Fonts","Liberation-Fonts.txt"},{"DejaVu Fonts","DejaVu-Fonts.txt"},{"Barlow Condensed OFL","barlow-condensed-OFL.txt"},{"DM Sans OFL","dm-sans-OFL.txt"},
  {"Codigo fuente correspondiente","PDF_SOURCE_RELEASE.md"}
 };
 // Open the appropriate legal notice directly (copyright, warranty, permission
 // and where the full licenses are located), with a dedicated document index.
 nvLegalReadPage(tr("Copyright y licencias"),nvLegalSummary());if(stop)return;
 List items;for(const auto &d:docs)items.push_back(tr(d.title));int pos=0;
 while(!stop&&aptMainLoop()){
  int i=pick("Licencias de terceros",items,pos,"A  Elegir    B  Atras");if(i<0)return;
  std::string text;if(!*docs[i].file)text=nvLegalSummary();
  else if(!nvLegalRead(docs[i].file,text))text=nvLegalSummary()+"\n\n"+tr("Documento no disponible. Consulta el paquete de codigo fuente.");
  nvLegalReadPage(items[i],text);
 }
}

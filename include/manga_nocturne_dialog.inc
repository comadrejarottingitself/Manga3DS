#include "visual/nocturne_polish_art.h"
#include "visual/nocturne_tour_fonts.h"
#include "visual/nocturne_reading_demo.h"
#include "visual/nocturne_star_qr.h"
namespace TFont=nocturne_tour_fonts;
namespace TourArt=nocturne_polish_art;
// The same draw functions are called by the production UI and native host
// screenshot harness. User data is passed explicitly; no invented progress.
static void nvWrap(Canvas&c,int x,int y,const string&text,const ink::Font&f,int maxW,int maxLines,int lineH,int color){
 size_t off=0;
 for(int row=0;row<maxLines&&off<text.size();row++){
  size_t end=off,space=off;int width=0;
  while(end<text.size()){
   size_t n=end;auto cp=Canvas::nextCodepoint(text,n);int aw=f.advance[Canvas::glyphIndex(cp)];
   if(width+aw>maxW)break;width+=aw;if(cp==' ')space=end;end=n;
  }
  if(end==off){Canvas::nextCodepoint(text,end);}
  if(end<text.size()&&space>off)end=space;
  string line=text.substr(off,end-off);
  c.type(x,y,line,color,f,x+maxW);
  off=end;while(off<text.size()&&text[off]==' ')off++;
  y+=lineH;
 }
}
static NV::Backdrop nvDialogBackdrop;
static void nvDialogTop(Canvas&t,const string&title,const string&detail,const string&tip,int percent,bool loading=false){
 if(!t.ready())return;
 nvDialogBackdrop.draw(t,0,nullptr,0,0,nvNow(),false);
 nvSystem(t);nvLabel(t,17,45,tr("Manga3DS"),120);
 int shift=(v4anim.fx==V4Fx::Detail||v4anim.fx==V4Fx::Error)?(256-nvPhase())*8/256:0;
 if(Canvas::width(title,NFont::hero35)<=350)NV::rotatedText(t,16-shift,69,title,NFont::hero35,-5,nvIvory,365,nvInk,nvCar(),0);
 else nvWrap(t,20-shift,61,title,NFont::section26,360,2,29,nvIvory);
 // The compact font remains fallback for long/error messages; short text now
 // reads at full native 15px rather than relying on a sparse tiny label.
 const bool longDetail=Canvas::width(detail,TFont::body15)>900;
 nvWrap(t,20,127,detail,longDetail?NFont::ui11:TFont::body15,360,3,longDetail?14:18,nvIvory);
 if(percent>=0){
  NV::segmented(t,20,180,270,6,percent,15,nvAccent());
  t.type(301,176,to_string(max(0,min(percent,100)))+"%",nvIvory,NFont::status10,392);
 }else if(loading){
  int step=(nvNow()/80)%12;for(int i=0;i<12;i++)t.rect(21+i*10,185,7,3,i==step?nvGreen:nocturne_theme::Tone(0x38282e));
 }
 nvAngledButton(t,13,212,min(371,max(100,Canvas::width(tip,NFont::ui11)+22)),23,tip,true,NFont::ui11,7);
 nvActionFx(t,199);
}
static void nvDialogBottom(Canvas&b,const string&title,const List&items,int index,const string&detail,bool topReady){
 if(!b.ready())return;
 nvBase(b);
 if(items.size()==1||items.empty()){
  if(title==tr("Descarga completada"))nvHeader(b,tr("Descargas"),"SD");
  else if(title==tr("Error"))nvHeader(b,tr("Error"),"");
  else if(title==tr("Favoritos"))nvHeader(b,tr("Favoritos"),"");
  // Reference .dialog: ivory surface / carmine border, black text.
  // Single-item notice and progress view enlarge enough for localized detail.
  int offset=(v4anim.fx==V4Fx::Confirm||v4anim.fx==V4Fx::Detail)?(256-nvPhase())*8/256:0;
  NV::slant(b,16,42+offset,292,154,5,nvInk);
  int pop=(v4anim.fx==V4Fx::Detail||v4anim.fx==V4Fx::Confirm)?offset:0;
  NV::slant(b,11-pop,37,298+2*pop,158,5,nvCar());
  NV::slant(b,16,42,288,148,3,nvIvory);
  if(v4anim.fx==V4Fx::Favorite||v4anim.fx==V4Fx::Complete||v4anim.fx==V4Fx::Error){
   int scale=18+(256-nvPhase())/12;
   NV::rotatedRect(b,276,66,scale+8,scale+8,-11,v4anim.fx==V4Fx::Error?0x94142e:nvCar());
   nvIcon(b,v4anim.fx==V4Fx::Favorite?visual::IconId::Star:v4anim.fx==V4Fx::Complete?visual::IconId::Check:visual::IconId::Error,276-scale/2,66-scale/2,nvIvory,scale);
  }
  const auto& modalTitleFont=Canvas::width(title,NFont::wordmark22)<=257?NFont::wordmark22:NFont::action13;
  b.type(27,51,title,nvInk,modalTitleFont,293);b.rect(28,78,256,1,nvCar());
  // Wide reader may still own the top framebuffer. Always show the notice
  // reason on physical bottom as well, even with no top canvas.
  const bool dense=Canvas::width(detail,TFont::body13)>830;
  nvWrap(b,27,87,detail,dense?NFont::ui11:TFont::body13,263,4,dense?14:16,nvInk);
  if(!items.empty())nvAngledButton(b,110,161,100,24,tr(items[0]),false,NFont::ui11,4);
  else nvAngledButton(b,110,161,100,24,tr("B  Cancelar"),false,NFont::ui11,4);
  b.type(13,216,topReady?"A / B":tr("A / B  Volver"),nvGrey,NFont::ui11,308);
  return;
 }
 int start=index/8*8;
 // Keep the validated R11C 8x25 hit grid; cream modal border and angular rows.
 b.rect(3,3,314,207,nvCar());
 int inset=v4anim.fx==V4Fx::Confirm?(256-nvPhase())/32:0;
 NV::slant(b,7+inset,6,306-2*inset,202,5,nvIvory);
 for(int i=start;i<min(start+8,(int)items.size());i++){
  int y=8+(i-start)*25;
  const bool active=index==i;
  // Layered active paper tab. The real 25px row hit grid is untouched.
  NV::slant(b,12,y+2,296,22,4,active?nvCar():nocturne_theme::Tone(0x49303a));
  NV::slant(b,10,y,296,22,5,active?nvIvory:nvInk);
  if(active){b.rect(11,y+4,3,14,nvCrimson());nvIcon(b,visual::IconId::Next,17,y+3,nvInk,15);}
  else b.rect(17,y+9,3,3,nvCar());
  const string item=tr(items[i]);const auto& f=Canvas::width(item,TFont::body13)<=258?TFont::body13:NFont::ui11;
  b.type(35,y+max(2,(22-f.height)/2),nvFit(item,f,264),active?nvInk:nvIvory,f,303);
 }
 b.type(12,219,tr("A  Elegir    B  Atras"),nvGrey,NFont::ui11,214);
 string pages=to_string(index+1)+"/"+to_string(items.size());
 b.type(308-Canvas::width(pages,NFont::status10),219,pages,nvIvory,NFont::status10,312);
}
#include "visual/nocturne_tour_input.h"
namespace ITour=nocturne_tour;
static visual::UiLang nvTourLang(Lang lang){return lang==Lang::En?visual::UiLang::En:lang==Lang::Ru?visual::UiLang::Ru:lang==Lang::Fr?visual::UiLang::Fr:lang==Lang::PtBr?visual::UiLang::PtBr:lang==Lang::It?visual::UiLang::It:visual::UiLang::Es;}
using TourPose=TourArt::Pose;
struct NvTourLines {
 string rows[6];int count=0;
 void assign(const string&s,const ink::Font&f,int width,int maxLines){count=0;size_t off=0;while(off<s.size()&&count<maxLines){size_t end=off,space=off;int w=0;while(end<s.size()){size_t n=end;auto cp=Canvas::nextCodepoint(s,n);int aw=f.advance[Canvas::glyphIndex(cp)];if(w+aw>width)break;w+=aw;if(cp==' ')space=end;end=n;}if(end==off)Canvas::nextCodepoint(s,end);if(end<s.size()&&space>off)end=space;rows[count++]=s.substr(off,end-off);off=end;while(off<s.size()&&s[off]==' ')++off;}}
 void draw(Canvas&c,int x,int y,const ink::Font&f,int lineHeight,int color,int limit,int visible=6)const{for(int r=0;r<count&&r<visible;r++)c.type(x,y+r*lineHeight,rows[r],color,f,limit);}
};
static const char* nvTourWord(visual::UiLang l,const char*es,const char*en,const char*ru,const char*fr,const char*pt,const char*it){return l==visual::UiLang::Ru?ru:l==visual::UiLang::En?en:l==visual::UiLang::Fr?fr:l==visual::UiLang::PtBr?pt:l==visual::UiLang::It?it:es;}
struct NvTourCopy {
 int lang=-1,step=-1,stage=-1;bool greet=false,required=false;
 string header,tag,heading,back,next,skip,index,language,practice,done,offline,modeLabel,chapterLabel,markLabel,rangeLabel,allLabel,runLabel,shortY,longY,readNext,revealLabel,modePath,starOn,starOff,openSearch,queryLabel,settingsHint,scanHint;
 string tabs[5],modes[4],options[3],greetingTitle,modeAdvice,modeWarning;
 NvTourLines speech,prompt,multiSpeech;
 void set(visual::UiLang l,const ITour::State& s){
  if(lang==(int)l&&step==s.lesson&&greet==s.greeting&&stage==s.stage&&required==s.required)return;
  lang=(int)l;step=s.lesson;greet=s.greeting;stage=s.stage;required=s.required;
  auto w=[&](const char*es,const char*en,const char*ru,const char*fr,const char*pt,const char*it)->const char*{return nvTourWord(l,es,en,ru,fr,pt,it);};
  tag=w("Tu recorrido","Your tour","Твой тур", "Ton parcours", "Seu percurso", "Il tuo percorso");greetingTitle=w("Bienvenido","Welcome","Добро пожаловать", "Bienvenue", "Boas-vindas", "Benvenuto");language=visual::LangLabel(l);
  back=w("B Atrás","B Back","B Назад", "B Retour", "B Voltar", "B Indietro");next=w("A Siguiente","A Next","A Далее", "A Suivant", "A Próximo", "A Avanti");skip=w("SELECT Omitir","SELECT Skip","SELECT Проп.", "SELECT Passer", "SELECT Pular", "SELECT Salta");readNext=w("R Siguiente","R Next","R Далее", "R Suivant", "R Próximo", "R Avanti");
  revealLabel=w("A Revelar","A Reveal","A Читать", "A Révéler", "A Revelar", "A Rivela");
  practice=w("PRUEBA","PRACTICE","ПРОБА", "ESSAI", "PRÁTICA", "PROVA");done=w("¡HECHO!","DONE!","ГОТОВО!", "TERMINÉ !", "PRONTO!", "FATTO!");offline=w("Ensayo sin conexión","Offline practice","Офлайн-пример", "Essai hors ligne", "Prática offline", "Prova offline");modeLabel=w("Modo de lectura","Reading mode","Режим чтения", "Mode de lecture", "Modo de leitura", "Modalità di lettura");modePath=w("Ajustes / Lectura / Modo","Settings / Reading / Mode","Настройки / Чтение / Режим", "Paramètres / Lecture", "Configurações / Leitura", "Impostazioni / Lettura");chapterLabel=w("Capítulo","Chapter","Глава", "Chapitre", "Capítulo", "Capitolo");
  markLabel=w("A Marca","A Mark","A Отметка", "A Marquer", "A Marcar", "A Segna");rangeLabel=w("X Rango","X Range","X Диапазон", "X Plage", "X Faixa", "X Intervallo");allLabel=w("Todos","All","Все", "Tous", "Todos", "Tutti");runLabel=w("Y Iniciar","Y Start","Y Старт", "Y Lancer", "Y Iniciar", "Y Avvia");shortY=w("Y Descargar","Y Download","Y Скачать", "Y Télécharger", "Y Baixar", "Y Scarica");longY=w("Mantén Y","Hold Y","Удерж. Y", "Maintiens Y", "Segure Y", "Tieni Y");
  starOn=w("Guardado de prueba","Practice favorite","Пробное избранное", "Favori d'essai", "Favorito de teste", "Preferito di prova");starOff=w("X Guardar","X Favorite","X В избранное", "X Favori", "X Favorito", "X Preferito");
  openSearch=w("X Buscar","X Search","X Поиск", "X Chercher", "X Buscar", "X Cerca");queryLabel=w("Manga de ejemplo","Sample manga","Пример манги", "Manga exemple", "Mangá de exemplo", "Manga di esempio");settingsHint=w("Ajustes  /  Tutorial","Settings  /  Tutorial","Настройки / Тур", "Paramètres / Tutoriel", "Configurações / Tutorial", "Impostazioni / Tutorial");
  tabs[0]=w("Inicio","Home","Главная", "Accueil", "Início", "Home");tabs[1]=w("Buscar","Search","Поиск", "Recherche", "Buscar", "Cerca");tabs[2]=w("Historial","History","История", "Historique", "Histórico", "Cronologia");tabs[3]="SD";tabs[4]=w("Ajustes","Settings","Настройки", "Paramètres", "Opções", "Opzioni");
  modeAdvice=w("Te recomiendo Normal.","I recommend Normal.","Советую обычный режим.", "Je conseille Normal.", "Recomendo Normal.", "Ti consiglio Normale.");
  modeWarning=w("Otros modos experimentales: pueden fallar.","Other modes are experimental and may fail.","Другие режимы экспериментальны: сбои.", "Autres modes expérimentaux : erreurs possibles.", "Os outros modos são experimentais: podem falhar.", "Gli altri modi sono sperimentali: possono fallire.");
  modes[0]=w("Normal","Normal","Обычный", "Normal", "Normal", "Normale");modes[1]=w("Horizontal","Landscape","Горизонт.", "Paysage", "Horizontal", "Orizzontale");modes[2]=w("Modo libro","Book View","Книга", "Mode livre", "Modo livro", "Modalità libro");modes[3]=w("Doble pantalla","Dual Screen","Два экрана", "Double écran", "Tela dupla", "Due schermi");
  options[0]=w("Interfaz","Interface","Интерфейс", "Interface", "Interface", "Interfaccia");options[1]=w("Lectura","Reading","Чтение", "Lecture", "Leitura", "Lettura");options[2]=w("Tutorial","Tutorial","Тур", "Tutoriel", "Tutorial", "Tutorial");
  if(greet){
   header=w("Prólogo","Prologue","Пролог", "Prologue", "Prólogo", "Prologo");heading=stage==0?w("Pasa.","Come in.","Заходи.", "Entre.", "Entre.", "Entra."):w("Tu biblioteca","Your library","Твоя манга", "Ta bibliothèque", "Sua biblioteca", "La tua libreria");index=stage==0?"01 / 02":"02 / 02";
   speech.assign(stage==0?w("Ah, un lector nuevo. Pasa.","Oh, a new reader. Come in.","О, новый читатель. Заходи.", "Oh, un nouveau lecteur. Entre.", "Ah, um novo leitor. Entre.", "Ah, un nuovo lettore. Entra."):w("Yo cuido los mangas. Tú solo tienes que disfrutar de la lectura.","I look after the manga. You just enjoy reading.","Я берегу мангу. А ты просто наслаждайся чтением.", "Je veille sur les mangas. Profite de ta lecture.", "Eu cuido dos mangás. Você só precisa aproveitar a leitura.", "Io mi occupo dei manga. Tu goditi la lettura."),TFont::body15,198,5);
   prompt.assign(stage==0?w("Idioma de interfaz seleccionado.","Interface language selected.","Язык интерфейса выбран.", "Langue de l'interface choisie.", "Idioma da interface selecionado.", "Lingua dell'interfaccia selezionata."):w("Configura tu idioma y explora a tu ritmo.","Set your language and explore at your pace.","Выбери язык и читай в своём темпе.", "Choisis ta langue et explore à ton rythme.", "Escolha seu idioma e explore no seu ritmo.", "Scegli la lingua ed esplora con calma."),TFont::body13,stage==0?260:147,5);
   return;
  }
  index="0"+to_string(step+1)+" / 0"+to_string(ITour::LessonCount);header=step==0?w("Explorar","Explore","Библиотека", "Explorer", "Explorar", "Esplora"):step==1?w("Pestañas","Tabs","Вкладки", "Onglets", "Abas", "Schede"):step==2?w("Buscar","Search","Поиск", "Recherche", "Buscar", "Cerca"):step==3?w("Leer","Read","Чтение", "Lire", "Ler", "Leggi"):step==4?w("Favoritos","Favorites","Избранное", "Favoris", "Favoritos", "Preferiti"):step==5?w("Descargas","Downloads","Загрузки", "Téléchargements", "Downloads", "Download"):w("Tu biblioteca","Your library","Твоя манга", "Ta bibliothèque", "Sua biblioteca", "La tua libreria");
  heading=step==0?w("Explora.","Explore.","Ищи.", "Explore.", "Explore.", "Esplora."):step==1?w("Cambia.","Switch.","Листай.", "Change.", "Mude.", "Cambia."):step==2?w("Encuentra.","Find it.","Найди.", "Trouve.", "Encontre.", "Trovalo."):step==3?w("A tu ritmo.","Your pace.","Твой ритм.", "À ton rythme.", "No seu ritmo.", "Con calma."):step==4?w("Guárdalo.","Keep it.","Сохрани.", "Garde-le.", "Salve.", "Conservalo."):step==5?w("Sin conexión","Offline","Офлайн", "Hors ligne", "Offline", "Offline"):w("Todo listo.","All set.","Готово.", "Tout est prêt.", "Tudo pronto.", "Tutto pronto.");
  const char* body=step==0?w("Usa la cruceta para elegir una portada. A abre el elemento seleccionado.","Use the D-pad to select a cover. A opens the selected item.","Выбери обложку крестовиной. A открывает выбранное.", "Choisis une couverture avec la croix. A ouvre la sélection.", "Use o direcional para escolher uma capa. A abre o item.", "Usa la croce per scegliere una copertina. A apre la selezione."):
   step==1?w("Pulsa L o R para recorrer las cinco pestañas.","Press L or R to switch between all five tabs.","Нажимай L или R для смены пяти вкладок.", "L et R changent les cinq onglets.", "L ou R alternam entre as cinco abas.", "Premi L o R per cambiare tra le cinque schede."):
   step==2?w("X abre la búsqueda. Prueba con una muestra local: no usa Internet.","X opens search. Try the local sample: no Internet needed.","X открывает поиск. Попробуй офлайн-пример.", "X ouvre la recherche. Essaie cet exemple hors ligne.", "X abre a busca. Experimente uma amostra offline.", "X apre la ricerca. Prova questo esempio offline."):
   step==3?w("Ajustes: Modo de lectura. Elige entre cuatro formas de leer.","Settings: Reading mode. Choose one of four views.","Настройки: режим чтения. Выбери один из четырёх.", "Paramètres : mode de lecture. Choisis l'un des quatre modes.", "Configurações: modo de leitura. Escolha um dos quatro modos.", "Impostazioni: modalità di lettura. Scegli una delle quattro viste."):
   step==4?w("En capítulos, X guarda la serie en Favoritos. X otra vez la quita.","In chapters, X saves a series to Favorites. X again removes it.","В главах X добавляет серию в избранное. Ещё X убирает.", "Dans Chapitres, X ajoute ou retire un favori.", "Em Capítulos, X adiciona ou remove a série dos Favoritos.", "Nei capitoli, X aggiunge o rimuove la serie dai Preferiti."):
   step==5?w("En capítulos, pulsa Y para uno o mantén Y para varios. Este ensayo no descarga nada.","In chapters, tap Y for one or hold Y for several. This practice downloads nothing.","В главах нажми Y для одной или удерживай для нескольких. Здесь нет загрузки.", "Dans Chapitres, Y pour un, maintiens Y pour plusieurs. Rien ne sera téléchargé.", "Em Capítulos, aperte Y para um, segure Y para vários. Este teste não baixa nada.", "Nei capitoli, premi Y per uno o tieni Y per più capitoli. La prova non scarica nulla."):
   w("Cambia idiomas y controles en Ajustes. Puedes repetir este recorrido cuando quieras.","Change languages and controls in Settings. Replay this tour any time.","В настройках меняй языки и управление. Тур можно повторить.", "Change langues et commandes dans Paramètres. Rejoue ce tutoriel à tout moment.", "Altere idiomas e controles nas Configurações. Repita o tutorial quando quiser.", "Cambia lingue e comandi nelle Impostazioni. Ripeti il tutorial quando vuoi.");
  if(step==ITour::Support){
   header="GitHub";heading=w("Apóyanos.","Support us.","Поддержи.", "Soutiens-nous.", "Apoie-nos.", "Sostienici.");
   body=w("Si disfrutas Manga3DS, una estrella en GitHub ayuda al proyecto. ¡Gracias!","Enjoying Manga3DS? A star on GitHub helps the project. Thank you!","Нравится Manga3DS? Звезда на GitHub помогает проекту. Спасибо!", "Si Manga3DS te plaît, une étoile sur GitHub aide le projet. Merci !", "Gosta do Manga3DS? Uma estrela no GitHub ajuda o projeto. Obrigado!", "Ti piace Manga3DS? Una stella su GitHub aiuta il progetto. Grazie!");
   scanHint=w("Escanea con tu móvil.","Scan with your phone.","Сканируй телефоном.", "Scanne avec ton téléphone.", "Escaneie com o celular.", "Scansiona col telefono.");
  }
  speech.assign(body,TFont::body15,step==3?342:198,5);
  multiSpeech.assign(w("A marca, X rango, Y ensaya. En la app SELECT marca todo; aquí toca Todos.","A marks, X range, Y tests. In the app SELECT marks all; here tap All.","A отметить, X диапазон, Y проба. В приложении SELECT: все; здесь коснись Все.", "A marque, X plage, Y essaie. Dans l'appli SELECT marque tout ; ici touche Tous.", "A marca, X faixa, Y testa. No app SELECT marca tudo; aqui toque Todos.", "A segna, X intervallo, Y prova. Nell'app SELECT segna tutto; qui tocca Tutti."),TFont::body15,198,5);
  prompt.assign(step==0?w("Cruceta o pantalla táctil: elige una.","D-pad or touch: select one.","Крестовина или касание: выбери.", "Croix ou écran : choisis.", "Direcional ou toque: escolha.", "Croce o touch: scegli."):
   step==1?w("L / R cambian la pestaña.","L / R switch tabs.","L / R меняют вкладку.", "L / R changent d'onglet.", "L / R mudam de aba.", "L / R cambia scheda."):
   step==2?w("X: abrir el ejemplo de búsqueda.","X: open the search sample.","X: открыть пример поиска.", "X : ouvrir l'exemple.", "X: abrir exemplo de busca.", "X: apri la ricerca di prova."):
   step==3?w("Cruceta: selecciona un modo.","D-pad: select a reading mode.","Крестовина: выбери режим.", "Croix : choisis un mode.", "Direcional: selecione um modo.", "Croce: scegli una modalità."):
   step==4?w("X cambia el estado de la estrella.","X toggles the star.","X меняет состояние звезды.", "X change l'étoile.", "X alterna a estrela.", "X cambia la stella."):
   step==5?w("A Marca · X Rango · Y Iniciar (en varios).", "A Mark · X Range · Y Start (in multi).", "A Отметка · X Диапазон · Y Старт.", "A Marquer / X Plage / Y Lancer.", "A Marcar / X Faixa / Y Iniciar.", "A Segna / X Intervallo / Y Avvia."):
   w("Repetir: Ajustes > Sistema > Tutorial.","Replay: Settings > System > Tutorial.","Повтор: Настройки > Система > Тур.", "Revoir : Paramètres > Système > Tutoriel.", "Rever: Configurações > Sistema > Tutorial.", "Ripeti: Impostazioni > Sistema > Tutorial."),TFont::body13,274,3);
  if(step==ITour::Support){next=w("A Terminar","A Finish","A Готово", "A Terminer", "A Terminar", "A Fine");prompt.assign(scanHint.c_str(),NFont::ui11,143,3);}
 }
};
static NvTourCopy nvTourCopy;
struct NvTourMotion {
 TourPose target=TourPose::Original,prev=TourPose::Original;int context=-1;uint32_t changed=0,last=0;bool valid=false;
 static TourPose desired(const ITour::State&s,uint32_t now){uint32_t age=s.age(now);
  if(s.greeting)return s.stage==0?TourPose::Welcome:(age<430?TourPose::Welcome:TourPose::Talk);
  if(s.lesson==ITour::Explore)return TourPose::Talk;
  if(s.lesson==ITour::Tabs)return s.focus%2?TourPose::Talk:TourPose::Left;
  if(s.lesson==ITour::Search)return TourPose::Think;
  if(s.lesson==ITour::ReadModes)return s.animated(now)?TourPose::Page:TourPose::Original;
  if(s.lesson==ITour::Favorite)return s.favorite&&s.animated(now)?TourPose::Celebrate:TourPose::Smile;
  if(s.lesson==ITour::Download)return s.queued&&s.animated(now)?TourPose::Celebrate:TourPose::Carry;
  if(s.lesson==ITour::Support)return TourPose::Smile;
  return TourPose::Celebrate;
 }
 void update(const ITour::State&s,uint32_t now){const int c=s.greeting?-2+s.stage:s.lesson;TourPose want=desired(s,now);if(!valid||c!=context||now<last){valid=true;context=c;target=prev=want;changed=now;}else if(want!=target){prev=target;target=want;changed=now;}last=now;}
 bool transitioning(uint32_t n)const{return valid&&prev!=target&&n-changed<120u;}
 void draw(Canvas&c,int x,int y,uint32_t n,uint32_t age){const int p=nvBootEase(int(min<uint32_t>(age,190u)*256/190));if(transitioning(n)){int a=nvBootEase(int((n-changed)*256/120));TourArt::Draw(c,prev,x-a*4/256,y,255-a*255/256);TourArt::Draw(c,target,x+4-a*4/256,y-(256-a)*3/256,a*255/256);}else{const bool awake=nvMotion()!=3;const uint32_t t=age%3600u;const int bob=awake&&age<2450u?int((age%960u<480u?age%960u:960u-age%960u)/160u):0;const auto pose=nvMotion()==1&&(target==TourPose::Original||target==TourPose::Reading||target==TourPose::Page)&&t>=3350u&&t<3530u?TourPose::Blink:target;TourArt::Draw(c,pose,x-(256-p)*16/256,y-(256-p)*8/256-bob,p*255/256);}}
};
static NvTourMotion nvTourMotion;
static unsigned nvTutorialPaintInterval(const ITour::State&s,uint32_t elapsed){if(s.age(elapsed)<2450||s.animated(elapsed)||nvTourMotion.transitioning(elapsed)||s.yPending)return 33;const uint32_t t=s.age(elapsed)%3600u;return nvMotion()==1&&t>=3000u&&t<3530u?50u:500u;}
static void nvTourCorner(Canvas&c,int x,int y,int col,bool right){c.rect(right?x-15:x,y,16,2,col);c.rect(right?x-1:x,y,2,11,col);}
// Deliberate comic-paper geometry. The top-level page layout can mirror left
// and right or become a wide panoramic strip without changing the controls.
static void nvIdentityBubble(Canvas&c,int x,int y,int w,int h,bool tailLeft){
 NV::slant(c,x+5,y+5,w,h,7,nvInk);NV::slant(c,x,y,w,h,7,nvCrimson());NV::slant(c,x+5,y+5,w-10,h-10,6,nvIvory);
 if(tailLeft){const NV::Point a[]={{x+7,y+h-38},{x-12,y+h-23},{x+10,y+h-18}};NV::polygon(c,a,nvIvory);}
 else{const NV::Point a[]={{x+w-7,y+h-38},{x+w+12,y+h-23},{x+w-10,y+h-18}};NV::polygon(c,a,nvIvory);}
}
static void nvIdentityStage(Canvas&c,int x,int y,int w,int h,int mirror){
 const NV::Point a[]={{x,y+15},{x+w,y},{x+w-9,y+h-6},{x+12,y+h}};NV::polygon(c,a,nocturne_theme::Tone(0x21121c));
 const NV::Point b[]={{x,y+15},{x+w,y},{x+w,y+3},{x,y+18}};NV::polygon(c,b,nvCrimson());
 for(int j=0;j<4;j++){int u=mirror?x+w-12-j*6:x+8+j*6;c.rect(u,y+24+j*3,3,14-j*2,nocturne_theme::Tone(0x693545));}
 nvTourCorner(c,x+3,y+7,nvGrey,false);nvTourCorner(c,x+w-2,y+h-12,nvGrey,true);
}
static void nvIdentityStar(Canvas&c,int x,int y,int r,int col){const NV::Point pts[]={{x,y-r},{x+r/4,y-r/4},{x+r,y-r/4},{x+r/3,y+r/8},{x+r*3/5,y+r},{x,y+r/2},{x-r*3/5,y+r},{x-r/3,y+r/8},{x-r,y-r/4},{x-r/4,y-r/4}};NV::polygon(c,pts,col);}
static void nvTourStamp(Canvas&c,int x,int y,const NvTourCopy& cp,const ITour::State&s,uint32_t now){
 if(!s.practiced)return;int slide=s.animated(now)?(256-nvBootEase(int((now-s.eventAt)*256/240)))*8/256:0;
 NV::slant(c,x+slide+2,y+2,91,21,5,nvInk);NV::slant(c,x+slide,y,91,21,5,nvCar());nvIcon(c,visual::IconId::Check,x+slide+7,y+3,nvIvory,14);c.type(x+slide+24,y+4,cp.done,nvIvory,NFont::tab9,x+slide+88);
}
// Reader previews are captures produced by the actual software scaler and
// mode geometry from original Manga3DS artwork for Midnight Platform. No network, decoder or reader
// state is touched by the tour; the four immutable surfaces are ROM data.
static void nvIdentityReader(Canvas&c,int x,int y,int w,int h,int mode){
 using namespace nocturne_reading_demo;
 if(mode<0||mode>=4||w<=0||h<=0)return;
 NV::slant(c,x,y,w,h,4,nvInk);
 // Preserve aspect ratio even in the small selectable thumbnails.
 const int sx=w<80?Bounds[mode][0]:0,sy=w<80?Bounds[mode][1]:0;
 const int sw=w<80?Bounds[mode][2]-sx:Width,sh=w<80?Bounds[mode][3]-sy:Height;
 int dw=w,dh=w*sh/sw;
 if(dh>h){dh=h;dw=h*sw/sh;}
 if(dw<=0||dh<=0)return;
 const int dx=x+(w-dw)/2,dy=y+(h-dh)/2;
 for(int py=0;py<dh;++py)for(int px=0;px<dw;++px){
  uint16_t v=nocturne_reading_demo::Pixels[mode][(sy+py*sh/dh)*Width+sx+px*sw/dw];
  int r=((v>>11)&31)*255/31,g=((v>>5)&63)*255/63,b=(v&31)*255/31;
  c.pixel(dx+px,dy+py,(r<<16)|(g<<8)|b);
 }
}
static void nvIdentityCover(Canvas&c,int x,int y,int w,int h,int variant,bool active){
 int lift=active?4:0; y-=lift;
 NV::slant(c,x+4,y+5,w,h,6,nvCar());NV::slant(c,x,y,w,h,5,active?nvIvory:nvInk);
 // A small abstract original sample cover. Colour separations evoke print, not
 // an existing title, downloaded image or third-party manga.
 const int palette[3]={0x69263a,0x3e3138,0x914650};c.rect(x+9,y+8,w-19,h-20,palette[variant%3]);
 const NV::Point p[]={{x+10,y+h-13},{x+w-10,y+9},{x+w-10,y+h-13}};NV::polygon(c,p,0x211a1e);
 c.rect(x+14,y+16,w-33,3,nvIvory);c.rect(x+14,y+22,w-40,2,nvGrey);c.rect(x+13,y+h-23,w-28,8,nvInk);
}
static void nvIdentityTop(Canvas&top,const ITour::State&s,const NvTourCopy&copy,uint32_t elapsed){
 if(!top.ready())return;uint32_t age=s.age(elapsed);
 nvDialogBackdrop.draw(top,0,nullptr,0,0,nvNow(),false);nvSystem(top);nvLabel(top,15,42,copy.tag,216);top.type(340,43,copy.index,nvIvory,NFont::status10,394);
 const int enter=nvBootEase(int(min<uint32_t>(age,210u)*256/210)),shift=(256-enter)*13/256;
 bool mirror=s.greeting?s.stage==0:s.lesson==ITour::Tabs||s.lesson==ITour::Favorite||s.lesson==ITour::Finish;
 // A distinct page composition: mirrored speech scenes, wide reader demo,
 // search lens/angled favorite star, download board; approved new mascot leads.
 if(!s.greeting&&s.lesson==ITour::ReadModes){
  nvIdentityStage(top,12,65,136,149,0);nvTourMotion.draw(top,12,73,elapsed,age);
  top.type(157,59,nvFit(copy.heading,NFont::wordmark22,232),nvIvory,NFont::wordmark22,398);
  nvIdentityReader(top,153+shift,83,236,102,s.focus);
  NV::slant(top,156,187,230,20,5,nvIvory);top.type(166,189,copy.modes[s.focus],nvInk,TFont::body15,380);
  top.type(157,208,"Midnight Platform",nvGrey,NFont::ui11,398);
  top.type(157,219,"Manga3DS / "+tr("Vista previa"),nvGrey,NFont::ui11,398);
  top.type(157,230,nvFit(copy.modePath,NFont::meta8,237),nvGrey,NFont::meta8,398);
 }else{
  const int mx=mirror?250:12;nvIdentityStage(top,mx,64,138,150,mirror?1:0);
  if(!s.greeting&&s.lesson==ITour::Favorite){nvIdentityStar(top,321,135,70,s.favorite?nvCrimson():nocturne_theme::Tone(0x4a2130));}
  if(!s.greeting&&s.lesson==ITour::Support){nvIdentityStar(top,81,135,65,nocturne_theme::Tone(0x4a2130));}
  if(!s.greeting&&s.lesson==ITour::Search){for(int dy=-63;dy<=63;dy++)for(int dx=-63;dx<=63;dx++){int rr=dx*dx+dy*dy;if(rr>3350&&rr<3800)top.pixel(79+dx,132+dy,nocturne_theme::Tone(0x77354a),105);}}
  nvTourMotion.draw(top,mx+(mirror?0:4),72,elapsed,age);
  const int bx=mirror?max(3,9-shift/2):155+shift,bw=mirror?230:230-shift,by=62;
  nvIdentityBubble(top,bx,by,bw,142,!mirror);
  const NvTourLines& body=s.lesson==ITour::Download&&s.multi?copy.multiSpeech:copy.speech;
  const bool editorial=body.count<=4 && Canvas::width(copy.heading,NFont::hero35)<bw-36;
  const auto& headline=editorial?NFont::hero35:NFont::wordmark22;
  // Oversized editorial typography when the localized line fits; compact
  // alternative avoids crowding long Russian/Spanish titles.
  NV::rotatedText(top,bx+13,by+5,copy.heading,headline,-5,nvInk,bw-25,-1,-1,0);
  const int rule=editorial?by+43:by+33;
  top.rect(bx+15,rule,bw-35,2,nvCar());
  const int visible=s.greeting&&!s.reveal?min(5,1+(int)age/155):5;
  body.draw(top,bx+14,rule+8,TFont::body15,18,nvInk,bx+bw-11,visible);
  if(!s.greeting&&s.lesson==ITour::Download&&s.queued)nvTourStamp(top,286,215,copy,s,elapsed);
 }
 if(!s.greeting){NV::segmented(top,17,220,137,5,(s.lesson+1)*100/ITour::LessonCount,ITour::LessonCount,nvAccent());if(s.practiced&&s.lesson!=ITour::Download){if(s.lesson==ITour::ReadModes)nvTourStamp(top,291,65,copy,s,elapsed);else nvTourStamp(top,287,214,copy,s,elapsed);}}
}
static void nvIdentityPanel(Canvas&c,int y=45,int h=138){NV::slant(c,12,y+4,299,h,6,nvInk);NV::slant(c,8,y,304,h,8,nvCar());NV::slant(c,13,y+5,294,h-10,6,nvIvory);}
static void nvIdentityBottom(Canvas&b,const ITour::State&s,const NvTourCopy&cp,uint32_t elapsed){
 if(!b.ready())return;nvBase(b);nvHeader(b,cp.header,cp.index);
 if(s.greeting){
  // Two-panel prologue: language seal then comic-volume cover/reveal.
  nvIdentityPanel(b,46,142);if(s.stage==0){nvIcon(b,visual::IconId::Check,30,70,nvCar(),34);b.type(80,67,cp.language,nvInk,NFont::wordmark22,294);b.rect(34,108,250,2,nvCar());cp.prompt.draw(b,34,120,TFont::body13,16,nvInk,285);}
  else{nvIdentityCover(b,28,63,92,111,0,true);nvLabel(b,137,69,cp.language,156);cp.prompt.draw(b,138,97,TFont::body13,16,nvInk,296);}
 }else if(s.lesson==ITour::Explore){
  nvIdentityPanel(b,44,150);b.type(23,50,cp.practice,nvCar(),NFont::meta8,118);
  for(int i=0;i<3;i++)nvIdentityCover(b,26+i*94,70,80,92,i,i==s.focus);
  cp.prompt.draw(b,24,173,NFont::ui11,13,nvInk,298,1);
 }else if(s.lesson==ITour::Tabs){
  nvIdentityPanel(b,47,142);NV::slant(b,24,63,56,30,5,nvInk);NV::slant(b,240,63,56,30,5,nvInk);b.type(44,68,"L",nvIvory,NFont::section26);b.type(260,68,"R",nvIvory,NFont::section26);
  const visual::IconId ids[]={visual::IconId::Home,visual::IconId::Search,visual::IconId::History,visual::IconId::Sd,visual::IconId::Settings};
  for(int i=0;i<5;i++){int x=4+i*63,y=112-(i==s.focus?7:0);bool active=i==s.focus;NV::slant(b,x+2,y+4,61,44,5,nvCar());NV::slant(b,x,y,61,44,5,active?nvIvory:nvInk);int fg=active?nvInk:nvGrey;nvIcon(b,ids[i],x+22,y+3,fg,17);b.type(x+max(2,(61-Canvas::width(cp.tabs[i],NFont::tab9))/2),y+25,cp.tabs[i],fg,NFont::tab9,x+59);}
  cp.prompt.draw(b,26,169,TFont::body13,15,nvInk,297,1);
 }else if(s.lesson==ITour::Search){
  nvIdentityPanel(b,44,151);NV::slant(b,23,56,274,38,5,nvInk);nvIcon(b,visual::IconId::Search,34,66,nvIvory,17);b.type(62,67,s.query?cp.queryLabel:cp.openSearch,nvIvory,TFont::body15,292);
  if(s.query){for(int i=0;i<3;i++){int y=105+i*25;bool on=i==s.focus;NV::slant(b,24,y,273,21,4,on?nvCar():nocturne_theme::Tone(0xd9d0c6));nvIcon(b,visual::IconId::Reader,35,y+3,on?nvIvory:nvInk,15);b.type(58,y+4,cp.queryLabel,on?nvIvory:nvInk,NFont::ui11,276);b.type(278,y+4,to_string(i+1),on?nvIvory:nvInk,NFont::status10,291);}}
  else{nvIcon(b,visual::IconId::Search,133,109,nvCar(),42);b.type(85,160,cp.offline,nvInk,NFont::ui11,291);}
 }else if(s.lesson==ITour::ReadModes){
  nvIdentityPanel(b,43,153);for(int i=0;i<4;i++){int x=16+(i%2)*148,y=54+(i/2)*56;bool on=i==s.focus;NV::slant(b,x+2,y+3,142,49,4,nvCar());NV::slant(b,x,y,142,49,4,on?nvIvory:0x272027);nvIdentityReader(b,x+7,y+5,48,38,i);int col=on?nvInk:nvIvory;b.type(x+61,y+14,cp.modes[i],col,NFont::ui11,x+138);if(on)nvIcon(b,visual::IconId::Check,x+118,y+31,nvCar(),13);}
  // Mascot's explicit recommendation and experimental-mode warning stay
  // visible in every selected reading-mode preview, including on first run.
  b.type(22,164,cp.modeAdvice,nvCar(),NFont::ui11,298);
  b.type(22,177,cp.modeWarning,nvInk,NFont::ui11,298);
 }else if(s.lesson==ITour::Favorite){
  nvIdentityPanel(b,45,150);nvIdentityCover(b,27,63,82,103,1,true);NV::slant(b,121,67,171,89,6,s.favorite?nvCar():nvInk);nvIdentityStar(b,203,104,30,s.favorite?nvIvory:nvGrey);b.type(130,138,s.favorite?cp.starOn:cp.starOff,s.favorite?nvIvory:nvGrey,NFont::ui11,290);cp.prompt.draw(b,25,177,NFont::ui11,13,nvInk,300,1);
 }else if(s.lesson==ITour::Download){
  nvIdentityPanel(b,44,151);
  for(int i=0;i<3;i++){int x=26+i*94;bool on=s.focus==i,marked=(s.marks&(1u<<i))!=0;NV::slant(b,x+3,73,80,49,5,nvCar());NV::slant(b,x,69-(on?3:0),80,49,5,on?nvInk:nocturne_theme::Tone(0x34252d));b.type(x+10,75-(on?3:0),cp.chapterLabel,nvIvory,NFont::tiny9,x+67);b.type(x+11,88-(on?3:0),to_string(i+1),nvIvory,NFont::section26,x+55);if(marked)nvIcon(b,visual::IconId::Check,x+56,90,nvIvory,17);}
  if(s.multi){nvAngledButton(b,15,134,91,32,cp.rangeLabel,s.anchor>=0,NFont::ui11,4);nvAngledButton(b,114,134,91,32,cp.allLabel,false,NFont::ui11,4);nvAngledButton(b,213,134,91,32,cp.runLabel,true,NFont::ui11,4);b.type(20,178,cp.markLabel,nvInk,NFont::ui11,298);b.type(252,178,to_string(s.count())+" / 3",nvInk,NFont::status10,298);}
  else{nvAngledButton(b,16,134,140,32,cp.shortY,true,NFont::action13,4);nvAngledButton(b,166,134,138,32,cp.longY,false,NFont::action13,4);b.type(22,178,s.queued?cp.done:cp.offline,nvInk,NFont::ui11,299);}
 }else if(s.lesson==ITour::Support){
  nvIdentityPanel(b,44,150);
  constexpr int n=nocturne_star_qr::Width,scale=3,qsize=(n+8)*scale;
  const int qx=20,qy=46+(146-qsize)/2;
  b.rect(qx,qy,qsize,qsize,0xFFFFFF);
  for(int y=0;y<n;y++)for(int x=0;x<n;x++)if(nocturne_star_qr::Modules[y][x])
   b.rect(qx+(x+4)*scale,qy+(y+4)*scale,scale,scale,0x000000);
  nvIdentityStar(b,224,77,21,nvCar());
  b.type(154,108,"github.com",nvInk,NFont::ui11,298);
  b.type(154,121,"comadrejarottingitself",nvInk,NFont::tiny9,298);
  b.type(154,134,"/Manga3DS",nvCar(),NFont::ui11,298);
  cp.prompt.draw(b,154,151,NFont::ui11,14,nvInk,298,3);
 }else{
  nvIdentityPanel(b,45,143);const visual::IconId ids[]={visual::IconId::Settings,visual::IconId::Reader,visual::IconId::Back};
  for(int i=0;i<3;i++){int x=26+i*94,y=70-(i==s.focus?3:0);NV::slant(b,x+3,y+4,83,56,5,nvCar());NV::slant(b,x,y,83,56,5,i==s.focus?nvIvory:nvInk);int fg=i==s.focus?nvInk:nvGrey;nvIcon(b,ids[i],x+32,y+5,fg,20);b.type(x+max(4,(83-Canvas::width(cp.options[i],NFont::tab9))/2),y+33,cp.options[i],fg,NFont::tab9,x+81);}
  cp.prompt.draw(b,24,143,TFont::body13,16,nvInk,297);
 }
 nvAngledButton(b,6,205,94,29,cp.back,false,NFont::action13,5);
 if(s.lesson==ITour::Support&&!s.greeting){
  b.type(113,216,nvTourWord((visual::UiLang)cp.lang,"Opcional","Optional","Необязательно","Facultatif","Opcional","Facoltativo"),nvGrey,NFont::ui11,211);
 }else if(s.required){
  b.type(113,216,nvTourWord((visual::UiLang)cp.lang,"Obligatorio","Required","Обязательно","Obligatoire","Obrigatório","Obbligatorio"),nvGrey,NFont::ui11,211);
 }else nvAngledButton(b,106,205,106,29,cp.skip,false,NFont::label10,5);
 const string& next=s.greeting&&!s.reveal&&s.age(elapsed)<480?cp.revealLabel:(s.lesson==ITour::Download&&s.multi?cp.readNext:cp.next);
 nvAngledButton(b,218,205,96,29,next,true,NFont::action13,5);
 if(!s.greeting)NV::segmented(b,112,197,97,4,(s.lesson+1)*100/ITour::LessonCount,ITour::LessonCount,nvAccent());
}
static void nvTutorialDraw(Canvas&top,Canvas&bot,Lang lang,const ITour::State&s,uint32_t elapsed){
 auto locale=nvTourLang(lang);nvTourCopy.set(locale,s);nvTourMotion.update(s,elapsed);nvIdentityTop(top,s,nvTourCopy,elapsed);nvIdentityBottom(bot,s,nvTourCopy,elapsed);
}
// Existing native render audit fixture compatibility (actual new renderer).
static void nvTutorialDraw(Canvas&top,Canvas&bot,Lang lang,bool greeting,int step,int preview,unsigned elapsed){ITour::State s(greeting,step);s.focus=min(preview,greeting?0:step==ITour::ReadModes?3:step==ITour::Tabs?4:2);if(greeting&&elapsed>=400)s.stage=1;nvTutorialDraw(top,bot,lang,s,elapsed);}
static unsigned nvTutorialPaintInterval(bool greeting,int step,uint32_t elapsed){ITour::State s(greeting,step);return nvTutorialPaintInterval(s,elapsed);}

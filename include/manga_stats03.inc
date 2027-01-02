// Local reading statistics only. No account, telemetry, network, or title list.
static void showStats03(){
 if(stop||!aptMainLoop()){stop=true;return;}
 auto*app=App::GetInstance();if(!app)return;
 const auto&store=app->ReadingStats();const time_t now=time(nullptr);
 const uint32_t today=now>0?reading_stats::DayOf((uint32_t)now):0;
 uint32_t current=0,best=0;store.Streaks(today,&current,&best);
 uint32_t day[7]={};uint32_t peak=0;for(int i=0;i<7;i++){if(today>=uint32_t(6-i))day[i]=store.SecondsOnDay(today-uint32_t(6-i));peak=max(peak,day[i]);}
 auto duration=[](uint32_t n){if(!n)return string("0m");char b[40];reading_stats::FormatDuration(n,b,sizeof b);return string(b);};
 const string labels[]={tr("Tiempo de lectura"),tr("Paginas leidas"),tr("Sesiones"),tr("Archivos completados")};
 const string values[]={duration(store.total_seconds()),to_string(store.total_pages()),to_string(store.total_sessions()),to_string(store.BooksFinishedTotal())};
 bool paint=true,armed=false;
 while(aptMainLoop()){
  if(paint){Canvas a(GFX_TOP),b(GFX_BOTTOM);nvBase(a);nvBase(b);nvHeader(a,nvFit(tr("Estadisticas"),NFont::section26,325),"03");nvHeader(b,nvFit(tr("Ultimos 7 dias"),NFont::section26,245),"B");
   for(int i=0;i<4;i++){const int x=13+(i%2)*195,y=55+(i/2)*83;a.rect(x,y,182,70,nvInk);a.rect(x,y,3,70,nvCar());a.type(x+10,y+8,nvFit(labels[i],NFont::ui11,160),nvGrey,NFont::ui11,x+174);a.type(x+10,y+29,nvFit(values[i],NFont::section26,160),nvIvory,NFont::section26,x+174);}
   a.type(15,224,tr("Datos guardados en la consola"),nvGrey,NFont::tiny9,385);
   b.type(16,46,tr("Total")+": "+duration(store.SecondsInRange(today>=6?today-6:0,today)),nvIvory,NFont::ui11,306);
   for(int i=0;i<7;i++){const int x=17+i*42;const int h=peak?int(uint64_t(day[i])*70/peak):0;b.rect(x,146-h,25,h,nvCar());b.type(x,151,nvFit(i==6?tr("Hoy"):"-"+to_string(6-i),NFont::tiny9,40),nvGrey,NFont::tiny9,x+40);}
   b.type(16,177,tr("Racha actual")+": "+to_string(current)+" "+tr("dias"),nvIvory,NFont::ui11,306);
   b.type(16,194,tr("Mejor racha")+": "+to_string(best)+" "+tr("dias"),nvGrey,NFont::ui11,306);
   b.type(16,221,tr("B  Volver"),nvIvory,NFont::ui11,306);gfxFlushBuffers();gfxSwapBuffers();paint=false;
  }
  gspWaitForVBlank();if(!aptMainLoop()){stop=true;return;}hidScanInput();u32 k=hidKeysDown();if(!hidKeysHeld())armed=true;
  if(armed&&(k&(KEY_B|KEY_A|KEY_START)))return;
 }
 stop=true;
}

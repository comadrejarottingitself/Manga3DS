// Foreground-only health hints. Never change the selected source or SD state.
u64 retry23[6]={};
int fail23[6]={};
int providerIndex23(const string &b){char p=providerOf(b);return p=='K'?0:p=='P'?1:p=='R'?4:p=='M'?5:p=='L'?2:3;}
template<class T> auto result23Impl(const T &n,int)->decltype(n.lastResult,int()){return (int)n.lastResult;}
template<class T> int result23Impl(const T &,long){return 0;}
template<class T> int result23(const T &n){return result23Impl(n,0);}
template<class T> auto status23Impl(const T &n,int)->decltype(n.lastStatus,long()){return n.lastStatus;}
template<class T> long status23Impl(const T &,long){return 0;}
template<class T> long status23(const T &n){return status23Impl(n,0);}
bool transport23(int rc,long status){
 return rc==CURLE_COULDNT_RESOLVE_HOST||rc==CURLE_COULDNT_CONNECT||
  rc==CURLE_OPERATION_TIMEDOUT||rc==CURLE_SSL_CONNECT_ERROR||
  rc==CURLE_GOT_NOTHING||rc==CURLE_SEND_ERROR||rc==CURLE_RECV_ERROR||
  status>=500||status==429;
}
void health23(const string &b,bool success,u64 now,int rc=0,long status=0){
 const char p=providerOf(b);if(p!='K'&&p!='P'&&p!='L'&&p!='I'&&p!='R'&&p!='M')return;
 const int i=providerIndex23(b);
 if(success){retry23[i]=0;fail23[i]=0;return;}
 if(rc==0&&status==0){retry23[i]=now+60000;fail23[i]=0;return;}
 if(!transport23(rc,status))return;
 // A timeout is often transient: short cooldown. Persistent transport or
 // server errors need two failures before the one-minute cooldown.
 if(rc==CURLE_OPERATION_TIMEDOUT&&status<400){retry23[i]=now+15000;fail23[i]=0;return;}
 if(++fail23[i]>=2){retry23[i]=now+60000;fail23[i]=0;}
}
long budget23(const string &b,u64 now){
 const int i=providerIndex23(b);
 const u64 until=retry23[i];
 bool otherReady=false;
 for(const auto &active:locale::ProvidersFor(contentLanguage)){
  const int j=providerIndex23(active);
  if(j!=i&&retry23[j]<=now)otherReady=true;
 }
 // 1200 ms was shorter than a cold TLS handshake (1.2-1.8 s in console logs).
 return until>now&&until-now<=60000&&otherReady?4000:4800;
}
string name23(const string &b){return providerLabel(b);}
void switching23(const string &b){
 const char p=providerOf(b);
 auto other=locale::ProvidersExcept(contentLanguage,p);
 const string next=other.empty()?providerLabel(b):providerLabel(other.front());
 display("Cambiando fuente",{},0,"B  Cancelar",name23(b)+tr(" no disponible. Probando ")+next);
}
struct Probe23 {
 string stage="Pendiente";
 long ms=0;
 bool ok=false;
 long status=0;
 int curl=0;
 string state="Pendiente";
 bool tested=false;
};
int providerIndex23b(const string &b){return providerIndex23(b);}
const char *probeProviderChar(const string &b){return b==K?"K":b==P?"P":b==L?"L":b==RSITE?"R":b==MSITE?"M":"I";}
template<class Client>
// imageSeconds is in seconds; end is an absolute osGetTime() deadline in ms.
bool probe23(Client &net,const string &b,Probe23 &r,u64 end,long imageSeconds=9L){
 string body,url,finalUrl;
 r.stage="Busqueda";
 const char *q=b==I?"Berserk":"vagabond";
 if(cancel||stop||!searchProvider(net,b,q,body,finalUrl,9L,end))return false;
 if(finalUrl.size()&&finalUrl.back()=='/')finalUrl.pop_back();
 url=finalUrl;
 if(b==RSITE){
  vector<RemangaCard> cards;
  if(!remangaParseCards(body,cards)||cards.empty())return false;
  url=cards.front().url;
  r.stage="Ficha";
  if(cancel||stop||!netGet(net,remangaApiUrl(url),body,"",nullptr,9L,end))return false;
 }else if(b==MSITE){
  vector<MangaLibCard> cards;
  if(!mangaLibParseCards(body,cards)||cards.empty())return false;
  url=cards.front().url;
  r.stage="Ficha";
  if(cancel||stop||!netGet(net,mangaLibApiUrl(url),body,"",nullptr,9L,end))return false;
 }else if(!series(url,b)){
  auto found=links(body,b);
  if(found.empty())return false;
  url=found.front();
  r.stage="Ficha";
  if(cancel||stop||!netGet(net,url,body,"",nullptr,9L,end))return false;
 }
 r.stage="Capitulos";
 auto chapters=fetchChapters(net,url,body,end,9L);
 if(chapters.empty()||cancel||stop||!netGet(net,chapters.front(),body,"",nullptr,9L,end))return false;
 r.stage="Imagen";
 auto imgs=fetchPages(net,chapters.front(),body,end,9L);
 if(imgs.empty()||cancel||stop)return false;
 const u64 now=osGetTime();
 if(now>=end)return false;
 if(imageSeconds>9L){
  const long seconds=(long)min<u64>((end-now)/1000,(u64)imageSeconds);
  if(seconds<=0||!netGet(net,imgs.front(),body,chapters.front(),nullptr,seconds,0))return false;
 }else if(!netGet(net,imgs.front(),body,chapters.front(),nullptr,imageSeconds,end))return false;
 if(!m3::imageCompleteBytes((const unsigned char*)body.data(),body.size()))return false;
 r.stage="OK";return true;
}
string probeState23(bool ok,long ms,int rc,long status,const string &stage){
 if(ok)return ms>=6000?"Lenta":"Disponible";
 if(rc==CURLE_SSL_CONNECT_ERROR||rc==CURLE_SSL_CERTPROBLEM||rc==CURLE_SSL_CACERT||rc==CURLE_SSL_CACERT_BADFILE||rc==CURLE_PEER_FAILED_VERIFICATION)return "Error TLS";
 // HTTP 200 on the image with a timeout means the CDN replied but the image
 // did not finish: the source is reachable but slow, so the state is "Lenta",
 // not "Error de imagen". Other transfer errors keep the generic handling.
 if(stage=="Imagen"&&status==200&&rc==CURLE_OPERATION_TIMEDOUT)return "Lenta";
 if(rc==CURLE_OPERATION_TIMEDOUT&&status<400)return "Tiempo agotado";
 if(rc!=CURLE_OK||status>=400||status==0)return "No disponible";
 // The image transfer completed but the payload is not a complete image.
 if(stage=="Imagen")return "Error de imagen";
 if(status==200&&(stage=="Capitulos"||stage=="Ficha"||stage=="Busqueda"))return "Error de formato";
 return "Error HTTP";
}
enum class SourceHint03{None,Clock,Network,Provider,Unknown};
static SourceHint03 sourceHint03(const Probe23*rows,int count){
 bool failed=false,network=false,provider=false;
 for(int i=0;i<count&&i<2;++i){
  const auto&r=rows[i];if(!r.tested||r.ok)continue;failed=true;
  if(r.state=="Error TLS")return SourceHint03::Clock;
  if(r.status==0&&(r.curl==CURLE_COULDNT_RESOLVE_HOST||r.curl==CURLE_COULDNT_CONNECT||r.curl==CURLE_OPERATION_TIMEDOUT))network=true;
  if(r.status>=400||r.state=="Error de formato"||r.state=="Error de imagen")provider=true;
 }
 if(network)return SourceHint03::Network;
 if(provider)return SourceHint03::Provider;
 return failed?SourceHint03::Unknown:SourceHint03::None;
}
static const char* sourceHintText03(SourceHint03 hint){
 switch(hint){
  case SourceHint03::Clock:return "Comprueba fecha y hora.";
  case SourceHint03::Network:return "Comprueba la conexion Wi-Fi.";
  case SourceHint03::Provider:return "Prueba otra fuente.";
  case SourceHint03::Unknown:return "Exporta el informe para revisar.";
  default:return "";
 }
}
static const char* sourceHintCode03(SourceHint03 hint){
 switch(hint){case SourceHint03::Clock:return "check-clock-tls";case SourceHint03::Network:return "check-network";case SourceHint03::Provider:return "try-alternate-provider";case SourceHint03::Unknown:return "review-report";default:return "none";}
}
static string diagnosticClock03(){
 const time_t now=time(nullptr);struct tm t;char stamp[48];
 return localtime_r(&now,&t)&&strftime(stamp,sizeof stamp,"%Y-%m-%d %H:%M",&t)?string(stamp):tr("No disponible");
}
// Local-only diagnostic for unexpected HOME exits. No provider probe, account,
// URLs, book names, filenames, or activity details. The marker is evidence of
// an unclean prior session, never proof of a crash (e.g. power loss is possible).
static bool exportSessionReport03(){
 string report="Manga3DS session diagnostics\nVersion: " BUILD_NAME "\nModel class: "+string(deviceNew3DS?"New":"Old")+" 3DS\nInterface: "+locale::Code(uiLang)+"\nContent: "+locale::Code(contentLanguage)+"\n";
 report+="Previous app session: "+string(previousExit03)+"\n";
 report+="Session marker: "+string(exitMarkerWritten03?"available":"unavailable")+"\n";
 report+="Unified library writes: "+string(libraryReady?"ready":"disabled")+"\n";
 report+="Console clock: "+diagnosticClock03()+"\n";
 uint64_t freeBytes=0,totalBytes=0;if(querySdFree(freeBytes,totalBytes))report+="SD free bytes: "+to_string(freeBytes)+"\n";
 report+="Note: unclean does not prove a crash; power loss or forced closure can also cause it.\n";
 report+="system-exit: the console requested closure; unclassified-return: no known explicit or system exit signal. Neither alone proves a crash.\n";
 const string file=path("session-report.txt");
 return report.size()<=4096&&atomicReplace(file,report)&&fileMatchesText(file,report);
}
static bool exportSourceReport03(const string*bases,const Probe23*rows,int count){
 // Deliberately never serialize response bodies, manga names, URLS or file paths.
 string report="Manga3DS source diagnostics\nVersion: " BUILD_NAME "\nModel class: "+string(deviceNew3DS?"New":"Old")+" 3DS\nInterface: "+locale::Code(uiLang)+"\nContent: "+locale::Code(contentLanguage)+"\n";
 report+="Previous app session: "+string(previousExit03)+"\n";
 report+="Session marker: "+string(exitMarkerWritten03?"available":"unavailable")+"\n";
 report+="Suggested check: "+string(sourceHintCode03(sourceHint03(rows,count)))+"\n";
 time_t now=time(nullptr);struct tm t;char stamp[48];if(localtime_r(&now,&t)&&strftime(stamp,sizeof stamp,"%Y-%m-%d %H:%M:%S",&t))report+="Console clock: "+string(stamp)+"\n";else report+="Console clock: unavailable\n";
 uint64_t freeBytes=0,totalBytes=0;if(querySdFree(freeBytes,totalBytes))report+="SD free bytes: "+to_string(freeBytes)+"\n";
 for(int i=0;i<count&&i<2;i++){const auto&r=rows[i];report+=string("Provider: ")+probeProviderChar(bases[i])+"\n";if(!r.tested){report+="Result: untested\n";continue;}report+="Stage: "+r.stage+"\nResult: "+r.state+"\nHTTP: "+to_string(r.status)+"\nCURL: "+to_string(r.curl)+"\nElapsed ms: "+to_string(r.ms)+"\n";}
 if(report.size()>4096)return false;persistDrainReturnMain();return atomicReplace(path("source-diagnostics.txt"),report)&&fileMatchesText(path("source-diagnostics.txt"),report);
}
void diagnostics23(){
 if(stop||!aptMainLoop()){stop=true;return;}
 const string before=err;
 const List active=locale::ProvidersFor(contentLanguage);
 const string bases[2]={active.size()>0?active[0]:K,active.size()>1?active[1]:P};
 const int count=min((int)active.size(),2);
 int run=0;
 while(!stop&&!cancel){
  ++run;
  Probe23 rows[2];
  bool fatal=false;
  for(int i=0;i<count;++i){
   Network net;
   net.isolated=true;
   const string b=bases[i];
   display("Comprobar fuentes",{},0,"B  Cancelar",name23(b)+"   /   "+to_string(i+1)+"/"+to_string(count));
   if(stop||cancel)break;
   u64 start=osGetTime();
   const bool slow=(b==L||b==I);
   rows[i].ok=probe23(net,b,rows[i],start+(slow?35000:15000),slow?25000L:9L);
   if(stop||cancel)break;
   rows[i].tested=true;
   rows[i].ms=(long)(osGetTime()-start);
   rows[i].status=status23(net);
   rows[i].curl=result23(net);
   if(net.lastResult==CURLE_FAILED_INIT){rows[i].stage="Inicio de red";fatal=true;rows[i].curl=(int)net.lastResult;}
   rows[i].state=probeState23(rows[i].ok,rows[i].ms,rows[i].curl,rows[i].status,rows[i].stage);
   if(!fatal && (rows[i].ok||((rows[i].stage=="Busqueda"||rows[i].stage=="Ficha")&&
      (rows[i].curl!=CURLE_OK||rows[i].status>=500))))health23(b,rows[i].ok,osGetTime(),rows[i].curl,rows[i].status);
   audit19::httpf("probe23 provider=%s name=%s run=%d stage=%s ms=%ld status=%ld curl=%d ok=%d state=%s\n",
     probeProviderChar(b),name23(b).c_str(),run,rows[i].stage.c_str(),rows[i].ms,
     rows[i].status,rows[i].curl,rows[i].ok?1:0,rows[i].state.c_str());
   if(fatal)break;
  }
  if(stop||cancel)break;
  audit19::flushAll();
  Canvas a(GFX_TOP),d(GFX_BOTTOM);
  a.rect(0,0,400,240,bg);d.rect(0,0,320,240,bg);
  a.label(16,12,tr("Estado de fuentes"),white,2);
  for(int i=0;i<count;++i){
   const auto &r=rows[i];int y=36+i*43;
   bool slow=r.ok? r.ms>=6000 : (r.state=="Lenta"||r.state=="Tiempo agotado");
   bool ok=r.ok;
   int color=(!ok&&r.state!="Lenta"&&r.state!="Tiempo agotado")?red:slow?0xffc247:0x50dd92;
   a.rect(12,y,376,38,panel);a.rect(12,y,4,38,color);
   a.label(24,y+7,"["+providerLang(bases[i])+"] "+name23(bases[i]),white);
   a.label(268,y+7,to_string(r.ms)+" ms",muted);
   a.label(24,y+22,!r.tested?tr("No comprobada"):ok?tr(slow?"Lenta":"Disponible"):(r.state=="Error TLS"||r.state=="Error HTTP"||r.state=="Error de formato"||r.state=="Error de imagen"||r.state=="Lenta"||r.state=="Tiempo agotado"?tr(r.state.c_str()):tr("No disponible")),color);
  }
  a.label(16,218,tr("Prueba desde esta consola"),muted);
  d.label(16,30,tr("Conexion, busqueda, ficha, capitulos e imagen"));
  d.label(16,56,tr("Reloj de la consola")+": "+diagnosticClock03(),muted);
  const auto hint=sourceHint03(rows,count);
  if(hint!=SourceHint03::None)d.label(16,82,tr(sourceHintText03(hint)),hint==SourceHint03::Clock?0xffc247:muted);
  d.label(16,112,tr("X Exportar informe"),muted);
  d.label(16,190,fatal?tr("B  Volver"):tr("A  Repetir       B  Volver"),white);
  gfxFlushBuffers();gfxSwapBuffers();
  bool repeat=false,armed=false;
  while(aptMainLoop()){
   gspWaitForVBlank();if(!aptMainLoop()){stop=true;break;}hidScanInput();u32 key=hidKeysDown();
   if(key&KEY_B)break;
   if(key&KEY_X){notice(exportSourceReport03(bases,rows,count)?tr("Informe guardado en la SD"):tr("Error de escritura"));repeat=false;break;}
   if(!(hidKeysHeld()&KEY_A))armed=true;
   if(armed&&!fatal&&(key&KEY_A)){repeat=true;break;}
   // START has no exit label on this screen. Return to the app menu,
   // never terminate the process on an accidental press.
   if(key&KEY_START)break;
  }
  if(!repeat)break;
 }
 err=before;cancel=false;
}

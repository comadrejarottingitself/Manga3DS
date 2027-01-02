// The 400x240 + 320x240 composition below maps the approved Nocturne V4 CSS
// directly into native drawing calls. The real data/controller remains R11C.
static NV::Backdrop nvBackdrop;
static string nvLastHero;
static map<string,string> nvRealTitles,nvRealAuthors;
static void nvStoreMeta(const string&u,const string&title,const string&author){
 if(!title.empty()){
  if(nvRealTitles.size()>=128&&!nvRealTitles.count(u))nvRealTitles.erase(nvRealTitles.begin());
  nvRealTitles[u]=utf8Prefix(title,100);
 }
 if(!author.empty()){
  if(nvRealAuthors.size()>=128&&!nvRealAuthors.count(u))nvRealAuthors.erase(nvRealAuthors.begin());
  nvRealAuthors[u]=utf8Prefix(author,80);
 }
}
static string nvTitle(const string&u){
 auto i=nvRealTitles.find(u);return i==nvRealTitles.end()?titleOf(u):i->second;
}
static string nvAuthor(const string&u){
 auto i=nvRealAuthors.find(u);return i==nvRealAuthors.end()?"":i->second;
}
struct NVHeroTitle {
 string last,rows[2];int count=0;
 void Set(const string&s){
  if(s==last)return;
  last=s;rows[0].clear();rows[1].clear();count=0;
  size_t pos=0;
  while(pos<s.size()&&count<2){
   size_t start=pos,end=pos,space=pos;int width=0;
   while(end<s.size()){
    size_t next=end;auto cp=Canvas::nextCodepoint(s,next);
    int aw=NFont::hero35.advance[Canvas::glyphIndex(cp)];
    if(width+aw>222)break;
    width+=aw;if(cp==' ')space=end;end=next;
   }
   if(end==start){size_t next=start;Canvas::nextCodepoint(s,next);end=next;}
   if(end<s.size()&&space>start&&count==0)end=space;
   if(count==1&&end<s.size())rows[count++]=nvFit(s.substr(start),NFont::hero35,222);
   else rows[count++]=s.substr(start,end-start);
   pos=end;while(pos<s.size()&&s[pos]==' ')pos++;
  }
 }
};
static NVHeroTitle nvHeroTitle;
// Keep the existing cover-loader visible-list contract, but reuse the
// stored URL strings when animated dirty frames show the same cards.
static size_t nvVisibleCount=0;
static void nvBeginVisible(){nvVisibleCount=0;}
static void nvTrackVisible(const string&u){
 if(nvVisibleCount<visible.size()){if(visible[nvVisibleCount]!=u)visible[nvVisibleCount]=u;}
 else visible.push_back(u);
 ++nvVisibleCount;
}
static void nvFinishVisible(){if(visible.size()>nvVisibleCount)visible.resize(nvVisibleCount);}
// R11C-generated filenames end in " <provider>-<8 hex>.cbz".
 // Show the actual chapter number, never invent a chapter for arbitrary CBZs.
static string nvFileChapter(const string&file){
 if(file.size()<19||file.compare(file.size()-4,4,".cbz")!=0)return "";
 size_t suffix=file.size()-15,sep=file.rfind(" - ");
 if(file[suffix]!=' '||file[suffix+2]!='-'||sep==string::npos||sep+3>=suffix)return "";
 for(size_t i=suffix+3;i<suffix+11;i++){char x=file[i];if(!((x>='0'&&x<='9')||(x>='a'&&x<='f')||(x>='A'&&x<='F')))return "";}
 return file.substr(sep+3,suffix-sep-3);
}
// Four screen slots retain their current visual focus amount. A new
// selection starts from the in-flight value, including rapid reversals.
struct NVFocusTrack {
 int from[4]={},to[4]={},oldTab=-1,oldFirst=-1,selected=-1;
 uint32_t started=0;
 int amount(int i,uint32_t now)const{
  if(nvMotion()==3)return to[i];
  const uint32_t duration=nvMotion()==2?102u:170u;
  int p=min(256,int(min(duration,now-started))*256/(int)duration),ease=256-(256-p)*(256-p)/256;
  return from[i]+(to[i]-from[i])*ease/256;
 }
 void update(int t,int first,int p,uint32_t now){
  int i=p-first;if(i<0||i>=4)i=-1;
  if(t!=oldTab||first!=oldFirst){
   for(int k=0;k<4;k++)from[k]=to[k]=(k==i?256:0);
   oldTab=t;oldFirst=first;selected=i;started=now;return;
  }
  if(i==selected)return;
  for(int k=0;k<4;k++){from[k]=amount(k,now);to[k]=(k==i?256:0);}
  selected=i;started=now;
 }
};
static NVFocusTrack nvFocus;
static NV::CoverCache<112,144> nvTileCache[4];
static NV::CoverCache<164,212,hero_cover::Width,hero_cover::Height> nvHeroCache;
// Card drawing is constrained to its unchanged exact touch slot. Guard
// the slow fallback as well as native column copies; clipping never shifts
// the header/nav tap zones or leaves visible art outside its own target.
struct NVGridCanvas {
 Canvas& c;int x0,x1;const int w;
 NVGridCanvas(Canvas& canvas,int slot):c(canvas),x0(V4Layout::GridX+slot*V4Layout::GridStep),x1(x0+V4Layout::GridStep),w(canvas.w){}
 void pixel(int x,int y,int col,int a=255){
  if(x>=x0&&x<x1&&y>=V4Layout::GridY&&y<V4Layout::GridEnd)c.pixel(x,y,col,a);
 }
 void rect(int x,int y,int width,int h,int color){
  int l=max(x,x0),r=min(x+width,x1),t=max(y,V4Layout::GridY),b=min(y+h,V4Layout::GridEnd);
  if(l<r&&t<b)c.rect(l,t,r-l,b-t,color);
 }
 uint8_t* column(int x,int y,int count){
  if(x<x0||x>=x1||y>=V4Layout::GridEnd||count<=0||y-count+1<V4Layout::GridY)return nullptr;
  return c.column(x,y,count);
 }
 void type(int x,int y,const string&text,int col,const ink::Font&f,int limit){
  if(x<x0||y<V4Layout::GridY||y+f.height>V4Layout::GridEnd)return;
  // Font stride can exceed a glyph's advance (italic overhang). Render
  // through this same clipped sink, not the unconstrained Canvas text path.
  int edge=min(limit,x1);size_t pos=0;
  while(pos<text.size()){
   const int g=Canvas::glyphIndex(Canvas::nextCodepoint(text,pos));
   if(x+f.advance[g]>edge)break;
   const uint8_t* a=f.alpha+g*f.height*f.stride;
   for(int j=0;j<f.height;++j)for(int i=0;i<f.stride;++i,++a)if(*a&&x+i<edge)pixel(x+i,y+j,col,*a);
   x+=f.advance[g];
  }
 }
};
static void nvCard(Canvas&c,const string&s,int cx,int cy,int w,int h,int angle,bool active,int number,bool tile,int slot=0){
 string u=owner(s);nvTrackVisible(u);cacheRead(u);const auto&p=artFor(u);
 const uint8_t*rgb=p.size()==92u*130u*3u?p.data():nullptr;
 const int f=tile?nvFocus.amount(slot,nvNow()):(active?256:0);
 NVGridCanvas grid(c,slot);
 // Center the card in the allocated 76×114 hit slice, not its old
 // visual top. Preserve angular pose; cap height so only tiny shadow
 // corners can ever be clipped, including a staggered tab entrance.
 cx=(grid.x0+grid.x1)/2;cy=127;
 if(tile&&v4anim.fx==V4Fx::Tab){
  const int p=max(0,min(256,(nvPhase()-slot*22)*2));
  cy+=7*(256-p)/256;
 }
 const int frame=2+(f>=128),frameCol=NV::mixColor(nocturne_theme::Tone(0x66505a),nvIvory,f*255/256);
 const int shadow=NV::mixColor(nvInk,nvCrimson(),f*255/256);
 int mw=w+(w*3*f)/(100*256),mh=h+(h*2*f)/(100*256);
 int tilt=tile?-1-5*f/256:angle,lift=tile?1*f/256:0;
 nvTileCache[slot].draw(grid,rgb,cx,cy-lift,mw,mh,tilt,frame,frameCol,shadow,3+f/128,3+f/128,76+24*f/256,92,130,grid.x0,grid.x1,V4Layout::GridY,V4Layout::GridEnd);
 if(tile){
  int x=cx-w/2+2,y=min(V4Layout::GridEnd-17,cy+h/2-14-lift);
  NV::slant(grid,x-1,y-1,w-2,15,2,nvInk);
  grid.rect(x,y-1,w-5,1,NV::mixColor(nocturne_theme::Tone(0x4c343d),nvCar(),f*255/256));
  grid.type(x+2,y+2,nvFit(nvTitle(u),NFont::tiny9,w-8),nvIvory,NFont::tiny9,x+w-5);
  if(number>=0){
   string ch=tab==3?nvFileChapter(s):"";
   string ord=ch.empty()?(number+1<10?"0":"")+to_string(number+1):"C"+ch;
   int badge=min(36,max(19,Canvas::width(ord,NFont::meta8)+4));
   NV::slant(grid,x+1,cy-h/2+2-lift,badge,12,2,active?nvCar():nvInk);
   grid.type(x+3,cy-h/2+3-lift,nvFit(ord,NFont::meta8,badge-4),nvIvory,NFont::meta8,x+badge);
  }
 }
}
static void nvDrawNav(Canvas&b,int current){
 b.rect(0,V4Layout::NavY,320,37,nocturne_theme::Tone(0x541023));
 b.rect(0,203,320,2,nvCrimson());
 const NV::Point rail[]={{0,236},{320,231},{320,240},{0,240}};NV::polygon(b,rail,nvCar());
 const visual::IconId icons[]={visual::IconId::Home,visual::IconId::Search,visual::IconId::History,visual::IconId::Sd,visual::IconId::Settings};
 const char* names[]={"Inicio","Buscar","Historial","SD","Ajustes"};
 for(int i=0;i<5;i++){
  const int x=4+i*62,y=i==current?199:206,w=60,h=i==current?37:30;
  if(i==current){
   const NV::Point q[]={{x+4,y+3},{x+w,y-1},{x+w-5,y+h-4},{x,y+h}};
   NV::polygon(b,q,nvCar());
   const NV::Point inner[]={{x+4,y+2},{x+w-1,y-2},{x+w-6,y+h-5},{x,y+h-1}};
   NV::polygon(b,inner,nvIvory);
   b.rect(x+9,y+h-5,w-22,1,nvCar());
   if(v4anim.fx==V4Fx::Tab){int phase=nvPhase();const NV::Point swipe[]={{x,y},{x+w*(256-phase)/256,y},{x+w*(256-phase)/256-4,y+h},{x,y+h}};NV::polygon(b,swipe,nvCar(),100*(256-phase)/256);}
  }else {
   NV::slant(b,x,y,w,h,4,nocturne_theme::Tone(0x482832));
   NV::slant(b,x+1,y+1,w-2,h-2,4,nvInk);
  }
  const int col=i==current?nvInk:nvGrey;
  nvIcon(b,icons[i],x+22,y+3,col,16);
  string lab=i==4&&uiLang==Lang::PtBr?"Opções":i==4&&uiLang==Lang::It?"Opzioni":tr(names[i]);int tw=Canvas::width(lab,NFont::tab9);
  b.type(x+max(3,(w-tw)/2),y+18,lab,col,NFont::tab9,x+w-3);
 }
}
// Paint-only last-hero memo. Exact URL identity, including negative
// lookups; never used by provider switching or other action dispatch.
// Owners are the current home inner-loop scope and chapter-view scope.
struct PaintAlternateMemo{
 bool valid=false;
 string key,value;
 void Clear(){valid=false;key.clear();value.clear();}
 void Remember(const string&u,const string&alt){
  Clear();
  if(u.size()>1024||alt.size()>1024-u.size())return;
  key=u;value=alt;valid=true;
 }
 string Find(const string&u){
  if(valid&&key==u)return value;
  string alt=reliableAlternateFor(u);
  Remember(u,alt);
  return alt;
 }
};
void info(string s,string note,string help,const string&action="",const string&progressOverride="",int overridePct=-1,PaintAlternateMemo*paintAlt=nullptr){
 note=tr(note);help=tr(help);
 Canvas t(GFX_TOP);if(!t.ready())return;
 const bool settings=tab==4;
 string u=settings||s.empty()?string():owner(s);
 heroCover.select(u,nvNow());
 if(!settings&&!s.empty()){nvLastHero=s;nvTrackVisible(u);cacheRead(u);}const auto&p=artFor(u);
 const uint8_t*rgb=p.size()==92u*130u*3u?p.data():nullptr;
 uint64_t key=rgb?1+strtoull(idof(u).c_str(),nullptr,10):0;
 const auto now=nvNow();
 if(nvBackdrop.select(key,rgb,92,130,now,nvMotion()==1)&&nvBackdrop.animating(now))nvKickBg();
 nvBackdrop.draw(t,now);
 nvSystem(t);
 // Actual source/status, not a fictional author or progress.
 string source=settings?"SYSTEM / DEEPNESS":s.empty()?BUILD_NAME " / DEEPNESS":starts(u,"https")?"["+providerLang(u)+"] "+providerLabel(u):tr("En la consola");
 if(starts(u,"https")){string alt=paintAlt?paintAlt->Find(u):reliableAlternateFor(u);if(!alt.empty())source+=" + "+providerLabel(alt);}
 t.type(15,38,nvFit(source,NFont::meta8,234),nvGrey,NFont::meta8,251);
 if(tab==3&&!s.empty()){string ch=nvFileChapter(s);if(!ch.empty())note=tr("Descargas")+" / "+tr("Capitulo ") + ch;}
 nvLabel(t,17,56,settings?tr("Ajustes"):note,225);
 if(settings){
  // Selected preference, rather than a stale manga cover. The value in
  // note is the actual row string from the controller, not a fictional setting.
  const size_t split=note.find(" / ");
  const string settingName=split==string::npos?note:note.substr(0,split);
  nvHeroTitle.Set(settingName);
  NV::rotatedTextLines(t,16,nvHeroTitle.count>1?79:92,nvHeroTitle.rows,nvHeroTitle.count,NFont::hero35,32,-4,nvIvory,235,nvInk,nvCar(),0);
  NV::rotatedRect(t,324,121,96,132,7,nocturne_theme::Tone(0x2a1921));
  NV::rotatedRect(t,319,113,96,132,7,nvCar());
  NV::rotatedRect(t,319,113,90,126,7,nvPanel());
  nvIcon(t,visual::IconId::Settings,289,84,nvIvory,60);
  t.rect(278,155,83,1,nvCrimson());
  t.type(285,161,"SYSTEM / 05",nvGrey,NFont::meta8,370);
  if(split!=string::npos)nvWrap(t,20,155,note.substr(split+3),NFont::ui11,235,2,13,nvIvory);
  t.type(20,185,nvFit(help,NFont::status10,235),nvGrey,NFont::status10,252);
 }else if(!s.empty()){
  nvHeroTitle.Set(nvTitle(u));
  int shift=(v4anim.fx==V4Fx::Focus||v4anim.fx==V4Fx::Tab)?(256-nvPhase())*9/256:0;
  int angle=v4anim.fx==V4Fx::Focus?-5-(256-nvPhase())*3/256:-5;
  int ty=nvHeroTitle.count>1?70:86;
  NV::rotatedTextLines(t,15-shift,ty,nvHeroTitle.rows,nvHeroTitle.count,NFont::hero35,32,angle,nvIvory,235,nvInk,nvCar(),0);
  const int pop=v4anim.fx==V4Fx::Focus?(256-nvPhase()):0;
  // Hero slides the cached high-quality angled raster rather than resampling
  // its entire image every animation frame. Tiles retain rotation/scale.
  const uint8_t* hi=heroCover.get(u);
  nvHeroCache.draw(t,hi?hi:rgb,324+pop*13/256,121+pop*3/256,112,162,7,4,nvIvory,nvInk,8,8,100,hi?hero_cover::Width:92,hi?hero_cover::Height:130);
  t.rect(378,32,15,2,nvIvory);t.rect(391,32,2,17,nvIvory);
  string author=nvAuthor(u);
  if(author.empty())author=starts(u,"https")?providerLabel(u):tr("En la consola");
  t.type(20,155,nvFit(author,NFont::author11,225),nvGrey,NFont::author11,250);
  const auto&pr=label12(s);
  if(!progressOverride.empty())t.type(20,176,nvFit(progressOverride,NFont::status10,230),nvIvory,NFont::status10,251);
  else if(!pr.first.empty())t.type(20,176,nvFit(pr.first,NFont::status10,230),nvIvory,NFont::status10,251);
  else t.type(20,176,nvFit(tab==3?s:note,NFont::status10,230),nvIvory,NFont::status10,251);
  const int pct=overridePct>=0?overridePct:(pr.second.count>0&&pr.second.page>=0?(pr.second.page+1)*100/pr.second.count:-1);
  if(pct>=0)NV::segmented(t,20,190,152,5,pct,15,nvAccent());
 }else{
  // The approved logo is true RGBA art. Its own transparent silhouette and
  // dark outlines are sufficient; no opaque plaque, rim or luminance matte.
  nocturne_art::DrawLogoSplash(t,14,79);
  if(tab==4||note==tr("Explorar"))nvDrawMascot(t,315,123,visual::MascotState::Read,2);
  t.type(20,181,BUILD_NAME,nvGrey,NFont::status10,290);
 }
 string a=action.empty()?tr("A  Abrir"):tr(action);
 string body=a;
 if(body.size()>=2&&body[1]==' '){body=body.substr(2);while(!body.empty()&&body[0]==' ')body.erase(0,1);}
 const int cw=min(240,max(127,Canvas::width(body,NFont::action13)+46));
 const NV::Point button[]={{11,211},{11+cw,205},{11+cw-8,231},{15,234}};
 NV::polygon(t,button,nvIvory);
 for(int j=-5;j<=5;j++)for(int i=-5;i<=5;i++){int rr=i*i+j*j;if(rr>=17&&rr<=27)t.pixel(29+i,220+j,nvInk);}
 if(!a.empty())t.type(26,215,a.substr(0,1),nvInk,NFont::tiny9,36);
 NV::rotatedText(t,40,212,body,NFont::action13,-3,nvInk,cw-43,-1,-1,0);
 nvIcon(t,visual::IconId::Next,11+cw-19,212,nvInk,11);
 string corner=settings?"SET / 05":s.empty()?help:(starts(u,"https")?string("ID / ")+idof(u).substr(0,4):"SD");
 t.rect(326,215,68,16,nvInk);
 t.type(331,219,nvFit(corner,NFont::meta8,60),nvIvory,NFont::meta8,394);
}
// Every screen draws from the same real vector, index and shelf state that
// the associated input handler uses. No fake catalog, no placeholder title.
// V4 keeps the selected manga's angled hero behind transient actions.
 // Actual queue/notice data are still rendered on bottom, no fake progress.
static bool nvRenderTransferHero(const string&parent,int index,int total,int overall){
 if(parent.empty())return false;
 string progress=tr("Capitulo ")+to_string(index)+"/"+to_string(total)+"   "+to_string(overall)+"%";
 nvBeginVisible();info(parent,"Descarga multiple","B  Cancelar","B Cancelar",progress,overall);nvFinishVisible();return true;
}
static bool nvRenderNoticeHero(const string&title){
 if(nvLastHero.empty()||title!=tr("Descarga completada"))return false;
 string selected=nvLastHero;
 nvBeginVisible();info(selected,title,"A / B  Volver","B Volver");nvFinishVisible();return true;
}
static string nvShelfLabel(const string&name){return tr(name=="Guardados"?"Favoritos":name=="Novedades"?"Novedades":name);}
struct NvShelfGeometry {List heads,labels,fitted;vector<int> natural,widths;Lang language=Lang::Es;int selected=-1;bool valid=false;};
static const NvShelfGeometry& nvShelfGeometry(const List&heads,int selected){static NvShelfGeometry c;if(c.heads!=heads||c.language!=uiLang){c.heads=heads;c.language=uiLang;c.labels.clear();c.natural.clear();for(const auto&h:heads){c.labels.push_back(nvShelfLabel(h));c.natural.push_back(max(36,min(126,Canvas::width(c.labels.back(),NFont::label10)+20)));}c.valid=false;}if(!c.valid||c.selected!=selected){c.widths=home_shelf_layout::Fit(c.natural,selected);c.fitted.clear();for(size_t i=0;i<c.widths.size();++i){bool active=(int)i==selected;c.fitted.push_back(c.widths[i]>0?nvFit(c.labels[i],active?NFont::label10:NFont::tab9,c.widths[i]-(active?9:10)):string());}c.selected=selected;c.valid=true;}return c;}
static int nvFilterWidth(const List&heads,int idx,int selected=0){const auto&g=nvShelfGeometry(heads,selected);return idx>=0&&idx<(int)g.widths.size()?g.widths[idx]:0;}
static int nvFilterHit(const List&heads,int x,int y,int selected=0){if(y<V4Layout::FilterY||y>=V4Layout::FilterEnd)return -1;return home_shelf_layout::Hit(nvShelfGeometry(heads,selected).widths,x);}
static void nvDrawMain(Canvas&b,const List&v,int p,int first,const List&heads,int shelf,bool searching,
 const string&queryText,const string&hint,const char*settingsPage=nullptr){
 if(!b.ready())return;
 nvBase(b);
 nvFocus.update(tab,first,p,nvNow());
 char section[12];snprintf(section,sizeof section,"%02d / 05",tab+1);
 nvHeader(b,tr(settingsPage?settingsPage:tabs[tab]),settingsPage?"B":section);
 if(settingsPage){
  // Touch button and B return to the parent category list.
  nvIcon(b,visual::IconId::Back,279,5,nvIvory,16);
 }
 if(tab==0){
  const auto&geometry=nvShelfGeometry(heads,shelf);int n=(int)geometry.widths.size(),filterX=10;
  if(home_shelf_layout::FirstVisible(geometry.widths)>0)b.type(2,44,"<",nvIvory,NFont::tab9,10);
  if(home_shelf_layout::LastVisible(geometry.widths)+1<n)b.type(311,44,">",nvIvory,NFont::tab9,320);
  for(int i=0;i<n;i++){
   int x=filterX,fw=geometry.widths[i];if(fw<=0)continue;filterX+=fw;
   const string&label=geometry.fitted[i];
   if(i==shelf){
    NV::rotatedRect(b,x+fw/2+2,52+2,fw-4,17,-3,nvCar());
    NV::rotatedRect(b,x+fw/2,52,fw-4,17,-3,nvIvory);
    NV::rotatedText(b,x+6,44,label,NFont::label10,-3,nvInk,fw-8,-1,-1,0);
   }
   else b.type(x+6,45,label,nvGrey,NFont::tab9,x+fw-2);
  }
  if(!v.empty()&&v[p]=="Estadisticas"){
   nvAngledButton(b,20,83,280,30,tr("A Ver estadisticas"),true,NFont::ui11,7);
   b.type(24,128,tr("Datos guardados en la consola"),nvGrey,NFont::ui11,295);nvDrawMascot(b,237,131,visual::MascotState::Read,1);
  }else if(!v.empty()&&v[p]=="Colecciones"){
   nvAngledButton(b,20,83,280,30,tr("A Abrir colecciones"),true,NFont::ui11,7);
   b.type(24,128,tr("Tus listas de manga"),nvGrey,NFont::ui11,295);nvDrawMascot(b,237,131,visual::MascotState::Read,1);
  }else if(!v.empty()&&v[p]=="Explorar catalogo"){
   nvAngledButton(b,20,83,280,30,tr("A Explorar catalogo"),true,NFont::ui11,7);
   b.type(24,128,tr("Generos y filtros"),nvGrey,NFont::ui11,295);nvDrawMascot(b,237,131,visual::MascotState::Read,1);
  }else if(v.empty()||v[p]=="Buscar manga"){
   nvAngledButton(b,20,83,280,30,tr("X  Buscar manga"),true,NFont::ui11,7);
   b.type(24,128,tr("Pulsa X para buscar una serie"),nvGrey,NFont::ui11,295);
   nvDrawMascot(b,237,131,visual::MascotState::Read,1);
  }else{
   // Native R11C shelf order, one shelf visible as the mockup filters
   // dictate. Up/down and a tap on a filter navigate all existing shelves.
   for(int q=first;q<min(first+4,(int)v.size());q++)if(q!=p)nvCard(b,v[q],45+(q-first)*76,121,68,100,-1,false,q,true,q-first);
   if(p>=first&&p<min(first+4,(int)v.size()))nvCard(b,v[p],45+(p-first)*76,121,68,100,-6,true,p,true,p-first);
  }
 }else if(tab==1){
  NV::slant(b,10,42,300,23,4,nvIvory);
  nvIcon(b,visual::IconId::Search,17,46,nvInk,14);
  b.type(37,46,nvFit(queryText.empty()?tr("Buscar manga..."):queryText,NFont::ui11,264),nvInk,NFont::ui11,302);
  for(int q=first;q<min(first+4,(int)v.size());q++)if(q!=p)nvCard(b,v[q],45+(q-first)*76,121,68,100,-1,false,q,true,q-first);
  if(!v.empty()&&p>=first&&p<min(first+4,(int)v.size()))nvCard(b,v[p],45+(p-first)*76,121,68,100,-6,true,p,true,p-first);
  if(v.empty()&&searching){b.type(20,97,tr("Buscando en fuentes"),nvGrey,NFont::ui11,300);for(int i=0;i<8;i++)b.rect(21+i*13,119,10,4,i==(int)(nvNow()/80%8)?nvGreen:nocturne_theme::Tone(0x38282e));}
 }else if(tab==4){
  for(int i=first;i<min(first+5,(int)v.size());i++){
   int y=42+(i-first)*30;
   const bool active=i==p;
   NV::slant(b,13,y+2,296,26,4,active?nvCar():0x151015);
   NV::slant(b,12,y,296,26,4,active?nvIvory:nocturne_theme::Tone(0x42303a));
   NV::slant(b,13,y+1,294,24,4,active?nvIvory:nvPanel());
   b.rect(14,y+5,3,16,active?nvCar():nvCrimson());
   b.type(24,y+6,nvFit(tr(v[i]),NFont::ui11,258),active?nvInk:nvIvory,NFont::ui11,286);
   if(active){
    int q=v4anim.fx==V4Fx::Focus?(256-nvPhase())*4/256:0;
    nvIcon(b,visual::IconId::Next,291-q,y+7,nvInk,12);
   }else b.rect(293,y+12,10,1,nocturne_theme::Tone(0x6e4554));
  }
 }else{
  // The reference History and SD both use cover grids. Show every real
  // entry in order, rather than a conventional list. History has no fake
  // shelf buttons. SD's delete header calls exactly the Y action.
  if(tab==3){
   nvAngledButton(b,12,42,296,22,tr("Y Eliminar"),!v.empty(),NFont::ui11,5);
   b.rect(22,46,12,2,v.empty()?nvGrey:nvInk);b.rect(25,44,6,2,v.empty()?nvGrey:nvInk);
   b.rect(24,49,2,9,v.empty()?nvGrey:nvInk);b.rect(30,49,2,9,v.empty()?nvGrey:nvInk);
   b.rect(24,57,8,1,v.empty()?nvGrey:nvInk);
  }else{
   b.type(13,45,tr("Historial")+" / "+to_string(v.size()),nvGrey,NFont::label10,300);
  }
  for(int q=first;q<min(first+4,(int)v.size());q++)if(q!=p)nvCard(b,v[q],45+(q-first)*76,121,68,100,-1,false,q,true,q-first);
  if(!v.empty()&&p>=first&&p<min(first+4,(int)v.size()))nvCard(b,v[p],45+(p-first)*76,121,68,100,-6,true,p,true,p-first);
  if(v.empty())b.type(20,90,tr("Sin capitulos"),nvGrey,NFont::ui11,300);
 }
 if(tab!=4&&p>=0&&p<(int)v.size()&&v[p]!="Buscar manga"){
  // A quiet real-data position rail gives context for horizontally paged shelves.
  const int count=(int)v.size(),pct=((p+1)*100)/max(1,count);
  b.rect(12,178,296,2,nocturne_theme::Tone(0x38282e));
  b.rect(12,178,max(2,296*pct/100),2,nvCar());
 }
 b.type(11,tab==4?189:188,nvFit(hint,NFont::tiny9,296),nvGrey,NFont::tiny9,309);
 nvActionFx(b,197);
 nvDrawNav(b,tab);
}

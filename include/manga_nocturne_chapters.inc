// Correct real 30-cell grid; all geometry remains within the 5 visible rows.
// Input routes use these exact coordinates, including y<208.
template<class Downloaded>
static void nvChapterPanel(Canvas&b,const string&title,const string&source,const string&alt,const List&chapters,
 int pos,bool selecting,bool favorite,const multidownload::Selection&sel,Downloaded isDownloaded,int cachedPending=-1){
 if(!b.ready()||chapters.empty())return;
 const int count=(int)chapters.size(),start=pos/30*30;
 nvBase(b);
 const NV::Point banner[]={{0,0},{320,0},{320,18},{0,30}};NV::polygon(b,banner,nvCar());
 const NV::Point stripe[]={{0,27},{320,15},{320,18},{0,30}};NV::polygon(b,stripe,nocturne_theme::Tone(0x561226));
 const string heading=tr("Capitulos");
 b.type(32,3,heading,nvInk,NFont::section26,220);
 b.type(29,0,heading,nvIvory,NFont::section26,217);
 if(selecting)b.type(231,7,to_string(sel.Count())+"/"+to_string(count),nvIvory,NFont::status10,309);
 nvIcon(b,visual::IconId::Back,8,7,nvIvory,16);
 if(!selecting)nvAngledButton(b,230,4,80,23,tr(favorite?"Guardada":"+ Guardar"),true,NFont::label10,4);
 NV::slant(b,9,33,302,alt.empty()?19:31,4,alt.empty()?nvPanel():nvIvory);
 b.type(15,35,nvFit(tr("Fuente: ")+source+(alt.empty()?"":" | "+alt),NFont::ui11,288),alt.empty()?nvIvory:nvInk,NFont::ui11,307);
 if(!alt.empty())b.type(15,49,tr("SELECT Cambiar fuente"),nvInk,NFont::tiny9,306);
 if(selecting){
  int pend=cachedPending;
  if(pend<0){pend=0;for(int i=0;i<count;i++)if(sel.Selected(i)&&!isDownloaded(i))++pend;}
  b.type(10,66,tr("Marcados: ")+to_string(sel.Count())+" / "+to_string(count)+"  "+tr("Pendientes: ")+to_string(pend),nvGrey,NFont::tiny9,308);
 }else b.type(10,66,tr("Capitulos")+" "+to_string(start+1)+" - "+to_string(min(start+30,count))+" / "+to_string(count),nvGrey,NFont::tiny9,308);
 for(int i=start;i<min(start+30,count);i++){
  const int idx=i-start,row=idx/6,x=9+(idx%6)*51,y=78+row*26;
  const bool marked=selecting&&sel.Selected(i),focus=i==pos;
  int color=focus?nvIvory:marked?nvCar():nvPanel();
  // Animated decorative rail only: body remains fully opaque/readable
  // and all physical hit targets remain available from the first frame.
  NV::slant(b,x+1,y+1,46,24,3,focus?nvCar():0x151015);
  NV::slant(b,x,y,46,24,3,focus?nvIvory:marked?nvCrimson():nocturne_theme::Tone(0x44313b));
  NV::slant(b,x+1,y+1,44,22,3,color);
  if(focus){
   int phase=v4anim.fx==V4Fx::Chapter?nvPhase():256;
   b.rect(x+4,y+21,max(2,38*phase/256),2,nvCar());
  }else if(v4anim.fx==V4Fx::Chapter){
   int phase=max(0,min(256,(nvPhase()-row*30)*2));
   if(phase)b.rect(x+3,y+22,40*phase/256,1,nvCrimson());
  }else b.rect(x+4,y+22,37,1,marked?nvAccent():nocturne_theme::Tone(0x5a3947));
  string n=nvFit(num(chapters[i]),NFont::ui11,34);
  b.type(x+(46-Canvas::width(n,NFont::ui11))/2,y+5,n,focus?nvInk:nvIvory,NFont::ui11,x+44);
  if(marked){int stamp=focus&&v4anim.fx==V4Fx::Mark?9+(256-nvPhase())*5/256:9;nvIcon(b,visual::IconId::Check,x+2,y+1,focus?nvCar():nvIvory,stamp);}
  if(isDownloaded(i))b.rect(x+39,y+3,4,4,nvGreen);
 }
 if(selecting){
  nvAngledButton(b,9,212,74,25,tr("Rango"),sel.HasAnchor(),NFont::ui11,4);
  nvAngledButton(b,85,212,74,25,tr("Todo"),false,NFont::ui11,4);
  nvAngledButton(b,161,212,74,25,tr("Nada"),false,NFont::ui11,4);
  nvAngledButton(b,237,212,74,25,tr("Iniciar")+" "+to_string(sel.Count()),sel.Count()>0,NFont::ui11,4);
 }else{
  nvAngledButton(b,9,212,104,25,tr("A  Leer"),true,NFont::ui11,5);
  nvAngledButton(b,116,212,99,25,tr("Y Descargar"),false,NFont::ui11,4);
  nvAngledButton(b,218,212,93,25,tr("Varios"),false,NFont::ui11,4);
 }
 nvActionFx(b,208);
}

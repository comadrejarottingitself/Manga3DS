static void nvDownloadPanel(Canvas&top,Canvas&bot,const string&file,int page,int pages,size_t bytes,
 int chapterIndex,int chapterTotal,int completed,int pending,int failed,int chapterPct,int overall,const string&status,bool hero=false){
 if(top.ready()&&!hero){
  nvDialogBackdrop.draw(top,0,nullptr,0,0,nvNow(),false);
  nvSystem(top);nvLabel(top,17,45,tr("Descarga multiple"),220);
  NV::rotatedText(top,15,68,nvFit(file,NFont::wordmark22,365),NFont::wordmark22,-5,nvIvory,368,nvInk,nvCar(),0);
  top.type(20,108,tr("Capitulo ")+to_string(chapterIndex)+"/"+to_string(chapterTotal)+"   "+to_string(page)+"/"+to_string(pages)+"   "+to_string(bytes/1024)+" KiB",nvIvory,NFont::status10,391);
  top.type(20,131,nvFit(tr("Hechos: ")+to_string(completed)+"  "+tr("Fallidos: ")+to_string(failed)+"  "+tr("Pendientes: ")+to_string(pending),NFont::ui11,365),nvGrey,NFont::ui11,391);
  top.type(20,151,tr("Progreso del capitulo")+" "+to_string(chapterPct)+"%",nvIvory,NFont::ui11,390);
  NV::segmented(top,20,166,360,6,chapterPct,15,nvAccent());
  top.type(20,181,tr("Progreso total")+" "+to_string(overall)+"%",nvIvory,NFont::ui11,390);
  NV::segmented(top,20,196,360,6,overall,15,nvAccent());
  nvAngledButton(top,11,214,220,22,tr("B  Cancelar"),true,NFont::ui11,6);
 }
 if(!bot.ready())return;
 nvBase(bot);
 nvHeader(bot,tr("Descargas"),"SD");
 // Cream modal like the HTML, with the two real independent counters.
 int shift=v4anim.fx==V4Fx::Download?(256-nvPhase())/16:0;
 NV::slant(bot,13+shift,45,296-shift,151,5,nvInk);NV::slant(bot,9,41,302,151,5,nvCar());
 NV::slant(bot,14,46,292,141,3,nvIvory);
 if(shift)bot.rect(14,46,shift,141,nvCar());
 bot.type(25,51,tr("Cola de descarga"),nvInk,NFont::wordmark22,300);
 bot.type(25,77,nvFit(file,NFont::tiny9,271),nvInk,NFont::tiny9,298);
 bot.type(25,92,tr("Capitulo ")+to_string(chapterIndex)+"/"+to_string(chapterTotal)+"  "+to_string(page)+"/"+to_string(pages),nvInk,NFont::ui11,299);
 NV::segmented(bot,25,108,269,6,chapterPct,15,nvCar());
 bot.type(25,121,tr("Progreso total")+" "+to_string(overall)+"%",nvInk,NFont::ui11,299);
 NV::segmented(bot,25,136,269,6,overall,15,nvCar());
 bot.type(25,150,nvFit(tr("Hechos: ")+to_string(completed)+"  "+tr("Fallidos: ")+to_string(failed)+"  "+tr("Pendientes: ")+to_string(pending),NFont::tiny9,270),nvInk,NFont::tiny9,298);
 if(!status.empty())bot.type(25,167,nvFit(status,NFont::ui11,270),nvCar(),NFont::ui11,300);
 else bot.type(25,167,tr("Cola secuencial: un capitulo cada vez"),nvInk,NFont::tiny9,300);
 nvAngledButton(bot,9,204,302,31,tr("Toca aqui o B  Cancelar"),true,NFont::ui11,6);
}

// Cinematic native original logo. Top framebuffer only: bottom still belongs
// to the RGB565 diagnostic console until App::InitScreens changes it.
// Time-based, skippable on any new key; never displays simulated init progress.
static int nvBootEase(int p){p=max(0,min(256,p));return 256-(256-p)*(256-p)/256;}
struct NvLogoReveal {
 Canvas& c;int threshold,opacity;
 void pixel(int x,int y,int col,int alpha=255){
  if(x+y/3>threshold||alpha<=0||opacity<=0)return;
  c.pixel(x,y,col,alpha*opacity/255);
 }
};
static void nvBootFrame(int phase){
 Canvas c(GFX_TOP);if(!c.ready())return;
 phase=max(0,min(256,phase));int p=nvBootEase(phase);
 c.rect(0,0,400,240,nvInk);
 // Angled red light and trailing darker blade, receding towards the right.
 const int slide=(256-p)*360/256;
 const NV::Point blade[]={{-102+slide,199},{400+slide,-17},{400+slide,42},{-102+slide,254}};
 const NV::Point shade[]={{-102+slide,215},{400+slide,-1},{400+slide,9},{-102+slide,225}};
 NV::polygon(c,blade,nvCar);NV::polygon(c,shade,nvCrimson);
 // Fine print texture remains away from the original art.
 for(int y=3;y<240;y+=8)for(int x=3;x<400;x+=8)if(x<38||x>362||y<54||y>183)c.pixel(x,y,0x68434d,44);
 if(phase<20)return;
 // A black editorial panel carries the official black-backed logo, preserving
 // its original palette/character outline rather than replacing it with text.
 const int reveal=nvBootEase(min(256,(phase-20)*256/120));
 const int dx=(256-reveal)*29/256;
 const NV::Point backing[]={{28-dx,67},{371-dx,54},{362-dx,176},{36-dx,190}};
 NV::polygon(c,backing,nvInk);
 // Diagonal wipe of the actual original logo. At rest threshold clears art.
 NvLogoReveal sink{c,25+reveal*455/256,min(255,reveal*255/135)};
 nocturne_art::DrawLogoSplash(sink,52-dx,67);
 if(reveal>180){
  const int a=(reveal-180)*255/76;
  c.rect(51,58,18,2,nvGrey);c.rect(51,58,2,12,nvGrey);
  c.rect(331,177,18,2,nvGrey);c.rect(347,167,2,12,nvGrey);
  // Build identity, not a fictional percentage bar. Text uses same fixed atlas.
  const string version="0.2.0  /  NOCTURNE";
  if(a>180)c.type((400-Canvas::width(version,NFont::status10))/2,204,version,nvGrey,NFont::status10);
 }
}
static void nvBoot(){
 const uint32_t start=nvNow();uint32_t last=start-40;
 while(aptMainLoop()){
  hidScanInput();const uint32_t now=nvNow(),dt=now-start;
  const bool skip=hidKeysDown()!=0;
  const int phase=skip||dt>=760?256:int(dt*256/760);
  if(now-last>=33||phase==256){last=now;nvBootFrame(phase);gfxFlushBuffers();gfxSwapBuffers();}
  gspWaitForVBlank();if(phase>=256)break;
 }
}

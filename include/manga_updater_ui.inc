// Update requests are initiated only by the explicit Settings action. Nothing
// runs at boot or in the background, and no title self-install is attempted.
static void nvUpdateManga3DS(){
 using namespace manga_updater;
 using UpdateResult=manga_updater::Result;
 cancel=false;
 if(!manga_online::InitNetwork()){notice("Error de red al actualizar");return;}
 CurlTransport transport;Release release;bool cancelledUpdate=false;u64 lastDraw=0;
 auto progress=[&](uint64_t done,uint64_t total){
  hidScanInput();if(hidKeysDown()&KEY_B)cancelledUpdate=true;if(!aptMainLoop()){stop=true;cancelledUpdate=true;}
  if(cancelledUpdate)return true;
  const u64 now=osGetTime();if(!lastDraw||now-lastDraw>=250){lastDraw=now;display("Comprobando actualizacion",{},0,"B  Cancelar","GitHub / Manga3DS",total?int(done*100/total):-1);}return false;
 };
 display("Comprobando actualizacion",{},0,"B  Cancelar","GitHub / Manga3DS");
 UpdateResult result=Check(transport,VERSION,release,progress);
 auto report=[&](UpdateResult r){switch(r){
  case UpdateResult::NoUpdate:notice("Ya tienes la ultima version");break;
  case UpdateResult::Cancelled:break;
  case UpdateResult::Network:notice("Error de red al actualizar");break;
  case UpdateResult::Invalid:notice("Actualizacion no verificada");break;
  case UpdateResult::Disk:notice("Error al guardar actualizacion");break;
  case UpdateResult::Exists:notice("El archivo de actualizacion ya existe");break;
  default:break;
 }};
 if(result!=UpdateResult::Ok){report(result);return;}
 List choices={"Cancelar"};std::vector<Kind> formats;
 if(release.cia.Valid()){choices.push_back("Descargar CIA (FBI)");formats.push_back(Kind::Cia);}
 if(release.hbl.Valid()){choices.push_back("Descargar 3DSX (manual)");formats.push_back(Kind::Hbl);}
 int pos=0;int selected=pick("Actualizacion disponible",choices,pos,"A  Elegir    B  Atras","Manga3DS "+release.version);
 if(selected<=0||selected>(int)formats.size()||stop)return;
 const Kind kind=formats[(size_t)selected-1];const Asset&asset=kind==Kind::Cia?release.cia:release.hbl;
 // A second explicit confirmation presents the exact format, new version and size.
 pos=0;const string detail=asset.name+" / "+to_string((asset.size+1048575)/1048576)+" MiB";
 if(pick("Confirmar descarga",{"Cancelar","Descargar"},pos,"A  Elegir    B  Atras",detail)!=1||stop)return;
 cancelledUpdate=false;lastDraw=0;
 auto downloadProgress=[&](uint64_t done,uint64_t total){
  hidScanInput();if(hidKeysDown()&KEY_B)cancelledUpdate=true;if(!aptMainLoop()){stop=true;cancelledUpdate=true;}
  if(cancelledUpdate)return true;u64 now=osGetTime();if(!lastDraw||now-lastDraw>=250){lastDraw=now;display("Preparando actualizacion",{},0,"B  Cancelar",asset.name,total?int(done*100/total):-1);}return false;
 };
 display("Preparando actualizacion",{},0,"B  Cancelar",asset.name);
 string staged;const string directory=kind==Kind::Cia?"sdmc:/cias":"sdmc:/manga3ds-updates";
 result=Stage(transport,release,VERSION,kind,directory,staged,downloadProgress);
 if(result!=UpdateResult::Ok){report(result);return;}
 // Only the verified, complete file appears at its final path. Existing
 // installations, saves, progress, downloaded manga and preferences untouched.
 pos=0;pick("Actualizacion verificada",{"Volver"},pos,"A / B  Volver",
   kind==Kind::Cia?"Instala el CIA con FBI desde /cias":"3DSX en /manga3ds-updates. Sustituye con la app cerrada");
}

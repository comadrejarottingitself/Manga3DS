static collections::Store collections03;static bool collLoaded03=false,collWritable03=false,collPrimary03=false;static string collText03;static u64 collRetryAt03=0;
static WorkRead03 readCollections03(const string&name,string&text,collections::Store&state){const string file=path(name);if(!readAllText(file,text,collections::MaxBytes)){string().swap(text);struct stat st{};errno=0;return stat(file.c_str(),&st)!=0&&errno==ENOENT?WorkRead03::Missing:WorkRead03::Unavailable;}if(!auxParseBudget03(text,collections::MaxLists+collections::MaxRefs,96,collections::MaxBytes)){string().swap(text);return WorkRead03::Unavailable;}if(!collections::Parse(text,state))return WorkRead03::Invalid;return WorkRead03::Valid;}
static void loadCollections03(){if(collLoaded03||osGetTime()<collRetryAt03)return;collLoaded03=loadAuxStore03("collections03",collections03,collText03,collPrimary03,collWritable03,readCollections03);collRetryAt03=collLoaded03?0:osGetTime()+5000;}
static bool commitCollections03(collections::Store&next){
 auxLowHeap03=false;loadCollections03();if(!collWritable03)return false;
 persistDrainReturnMain();const string file=path("collections03");
 if(collPrimary03?!fileMatchesText(file,collText03):!metadataMissing15(file)){collWritable03=false;return false;}
 const size_t bytes=collections::SerializedSize(next);
 if(bytes>collections::MaxBytes)return false;
 if(!network_buffer_guard::Allow(0,bytes+4096,collections::MaxBytes+4096,false)){auxLowHeap03=true;return false;}
 string text=collections::Serialize(next);
 if(!atomicReplace(file,text)||!fileMatchesText(file,text)){collWritable03=false;return false;}
 collections03=std::move(next);collText03=std::move(text);collPrimary03=true;return true;
}
static bool manageCollections03(const string&ref){
 bool member=!ref.empty()&&series(ref,base(ref));bool changed=false;int pos=0;
 while(!stop&&aptMainLoop()){
  loadCollections03();List labels;
  for(const auto&l:collections03.lists){bool has=find(l.refs.begin(),l.refs.end(),ref)!=l.refs.end();labels.push_back((member?(has?"[x] ":"[ ] "):"")+l.name+" ("+to_string(l.refs.size())+")");}
  labels.push_back(tr("Nueva coleccion"));int p=pick(tr("Colecciones"),labels,pos,"A Elegir / B Volver");
  if(p<0)return changed;
  enum class Edit{Create,Toggle,Rename,Remove};Edit edit=Edit::Create;
  unsigned id=0;string name;
  if((size_t)p==collections03.lists.size()){
   if(!collWritable03){notice(tr("Error de escritura"));continue;}
   name=keyinput();if(name.empty())continue;
  }else if((size_t)p<collections03.lists.size()){
   const auto&l=collections03.lists[p];id=l.id;
   if(member)edit=Edit::Toggle;
   else{
    int cur=0;auto action=pick(tr("Colecciones"),{tr("Abrir"),tr("Cambiar nombre"),tr("Eliminar coleccion"),tr("Cancelar")},cur,"A Elegir / B Volver",l.name);
    if(action<0||action==3)continue;
    if(action==0){
     if(l.refs.empty()){notice(tr("Sin resultados"));continue;}
     size_t bytes=l.refs.size()*64;for(const auto&r:l.refs)bytes+=r.size();
     if(!network_buffer_guard::Allow(0,bytes,collections::MaxBytes+collections::MaxRefs*64,false)){notice(tr("Memoria insuficiente"));continue;}
     List valid;valid.reserve(l.refs.size());for(const auto&r:l.refs)if(providerOf(r)&&series(r,base(r)))valid.push_back(r);
     if(valid.empty()){notice(tr("Sin resultados"));continue;}
     results=std::move(valid);query=l.name;cursor[1]=0;tab=1;return changed;
    }
    if(action==1){edit=Edit::Rename;name=keyinput();if(name.empty())continue;}
    else if(action==2){edit=Edit::Remove;int c=0;if(pick(tr("Confirmar"),{tr("Cancelar"),tr("Eliminar coleccion")},c,"A Elegir / B Volver",l.name)!=1)continue;}
    else continue;
   }
  }else continue;
  if(!collWritable03){notice(tr("Error de escritura"));continue;}
  if(!auxMutationBudget03(collText03.size(),collections::Count(collections03)+collections03.lists.size(),96,collections::MaxBytes,collections::MaxRefs+collections::MaxLists)){notice(tr("Memoria insuficiente"));continue;}
  // Opening and cancelling a list never clone the whole catalogue. A staged
  // copy is created only after the user chose an actual mutation.
  collections::Store next=collections03;bool mutation=false;
  switch(edit){
   case Edit::Create:mutation=collections::Create(next,name,id)&&(!member||collections::Toggle(next,id,ref));break;
   case Edit::Toggle:mutation=collections::Toggle(next,id,ref);break;
   case Edit::Rename:mutation=collections::Rename(next,id,name);break;
   case Edit::Remove:mutation=collections::Remove(next,id);break;
  }
  if(!mutation){notice(tr("Error de escritura"));continue;}
  if(commitCollections03(next))changed=true;else notice(tr(auxLowHeap03?"Memoria insuficiente":"Error de escritura"));
 }
 return changed;
}

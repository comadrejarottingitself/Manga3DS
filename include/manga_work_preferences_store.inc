static workprefs::Store workPrefs03;
static bool workLoaded03=false,workWritable03=false,workPrimary03=false;static string workText03;static u64 workRetryAt03=0;
// The SD text is already resident. Reserve room for parsed records and a
// transient row, rather than treating a low-memory parse as corrupt metadata.
static bool auxParseBudget03(const string&text,size_t maxRows,size_t perRow,size_t cap){
 const size_t rows=min(maxRows,(size_t)count(text.begin(),text.end(),'\n')+1);
 const size_t needed=text.size()+rows*perRow+4096;
 const size_t ceiling=cap+maxRows*perRow+4096;
 return network_buffer_guard::Allow(0,needed,ceiling,false);
}
static WorkRead03 readWork03(const string&name,string&text,workprefs::Store&store){const string file=path(name);if(!readAllText(file,text,workprefs::MaxBytes)){string().swap(text);struct stat st{};errno=0;return stat(file.c_str(),&st)!=0&&errno==ENOENT?WorkRead03::Missing:WorkRead03::Unavailable;}if(!auxParseBudget03(text,workprefs::MaxRecords,160,workprefs::MaxBytes)){string().swap(text);return WorkRead03::Unavailable;}if(!workprefs::Parse(text,store))return WorkRead03::Invalid;return WorkRead03::Valid;}
// Secondary metadata uses the same conservative recovery contract as the
// shared library: do not overwrite a valid backup with damaged or unreadable
// primary bytes. Restore only if the original still matches what was read.
static bool restoreAuxPrimary03(const string&name,WorkRead03 primary,const string&raw,const string&backup){
 if(primary!=WorkRead03::Missing&&primary!=WorkRead03::Invalid)return false;
 const string file=path(name),old=file+".old",tmp=file+".restore.new";
 persistDrainReturnMain();
 if(!fileMatchesText(old,backup))return false;
 if(primary==WorkRead03::Invalid){
  if(!fileMatchesText(file,raw))return false;
  bool saved=false;
  for(int n=1;n<=10;++n){
   const string dest=file+".corrupt"+(n==1?string():"."+to_string(n));
   if(fileMatchesText(dest,raw)){saved=true;break;}
   if(metadataMissing15(dest)){saved=writeSyncedText(dest,raw)&&fileMatchesText(dest,raw);break;}
  }
  if(!saved)return false;
 }else if(!metadataMissing15(file))return false;
 struct stat st{};errno=0;
 if(stat(tmp.c_str(),&st)==0){if(!S_ISREG(st.st_mode))return false;}else if(errno!=ENOENT)return false;
 if(!writeSyncedText(tmp,backup)||!fileMatchesText(tmp,backup)){remove(tmp.c_str());return false;}
 if(!fileMatchesText(old,backup)||(primary==WorkRead03::Missing?!metadataMissing15(file):!fileMatchesText(file,raw))){remove(tmp.c_str());return false;}
 errno=0;if(remove(file.c_str())!=0&&errno!=ENOENT){remove(tmp.c_str());return false;}
 if(rename(tmp.c_str(),file.c_str())!=0){remove(tmp.c_str());return false;}
 return fileMatchesText(file,backup)&&fileMatchesText(old,backup);
}
template<class Store,class Reader>
static bool loadAuxStore03(const string&name,Store&state,string&text,bool&primary,bool&writable,Reader read){
 auto p=read(name,text,state);primary=p==WorkRead03::Valid;
 if(primary){writable=true;return true;}
 string old;Store backup;auto b=read(name+".old",old,backup);
 if(b==WorkRead03::Valid){
  state=std::move(backup);
  if(restoreAuxPrimary03(name,p,text,old)){primary=true;writable=true;text=std::move(old);return true;}
 }
 writable=p==WorkRead03::Missing&&b==WorkRead03::Missing;
 string().swap(text);
 // A recoverable read/restore failure is retried at a bounded interval. A
 // genuinely invalid store remains read-only rather than erasing its bytes.
 return p!=WorkRead03::Unavailable&&b!=WorkRead03::Unavailable&&b!=WorkRead03::Valid;
}
static void loadWork03(){if(workLoaded03||osGetTime()<workRetryAt03)return;workLoaded03=loadAuxStore03("workPrefs03",workPrefs03,workText03,workPrimary03,workWritable03,readWork03);workRetryAt03=workLoaded03?0:osGetTime()+5000;}
static vector<string> workKeys03(const string&u,const RegisteredPairIndex03*index=nullptr){
 if(!workprefs::ValidRef(u)||!series(u,base(u)))return {};
 vector<string> keys={u};string a;
 if(index&&index->complete()){
  auto it=unifiedAlternates.find(u);
  if(it!=unifiedAlternates.end()&&suni::CompatiblePair(u,it->second))a=it->second;
  else if(const auto*p=index->Find(u))a=*p;
 }else a=registeredAlternateFor(u);
 if(a!=u&&workprefs::ValidRef(a)&&series(a,base(a))&&isReliablePair(u,a))keys.push_back(a);
 sort(keys.begin(),keys.end());return keys;
}
static bool auxLowHeap03=false;
static bool auxMutationBudget03(size_t bytes,size_t rows,size_t perRow,size_t cap,size_t maxRows){
 if(bytes>cap||rows>maxRows)return false;
 return network_buffer_guard::Allow(0,bytes*2+rows*perRow+8192,cap*2+maxRows*perRow+8192,false);
}
static bool writeWork03(const string&u,workprefs::Field f,int n){
 auxLowHeap03=false;loadWork03();if(!workWritable03)return false;
 if(!auxMutationBudget03(workText03.size(),workPrefs03.values.size(),160,workprefs::MaxBytes,workprefs::MaxRecords)){auxLowHeap03=true;return false;}
 auto keys=workKeys03(u);workprefs::Store next;
 if(!workprefs::Stage(workPrefs03,keys,f,n,u,next))return false;
 // The current bytes were already parsed and validated when loaded. Exact
 // streaming comparison proves unchanged identity without cloning the map.
 persistDrainReturnMain();const string file=path("workPrefs03");
 if(workPrimary03?!fileMatchesText(file,workText03):!metadataMissing15(file)){workWritable03=false;return false;}
 const size_t bytes=workprefs::SerializedSize(next);
 if(!network_buffer_guard::Allow(0,bytes+4096,workprefs::MaxBytes+4096,false)){auxLowHeap03=true;return false;}
 string text=workprefs::Serialize(next);
 if(!atomicReplace(file,text)||!fileMatchesText(file,text)){workWritable03=false;return false;}
 workPrefs03=std::move(next);workText03=std::move(text);workPrimary03=true;return true;
}
static bool manageCollections03(const string&ref);
static bool editWork03(const string&u){if(workKeys03(u).empty())return false;using F=workprefs::Field;const List status={tr("Automatico"),tr("Leyendo"),tr("Por leer"),tr("Terminado")},modes={tr("Ajuste global"),tr("Normal"),tr("Horizontal"),tr("Modo libro"),tr("Doble pantalla")},zooms={tr("Ajuste global"),"1.0x","1.5x","2.25x","3.0x","4.0x"},dirs={tr("Ajuste global"),tr("Derecha a izquierda"),tr("Izquierda a derecha")};const List*lists[]={&status,&modes,&zooms,&dirs};const vector<int> values[]={{-1,0,1,2},{-1,0,1,2,3},{-1,2,3,4,5,6},{-1,1,0}};const char*names[]={"Estado","Modo de lectura","Zoom inicial","Sentido de lectura"};int cursor03=0;bool changed=false;while(!stop&&aptMainLoop()){List labels;int current[4]={};loadWork03();const auto numbers=workprefs::GetNumbers(workPrefs03,workKeys03(u));for(int i=0;i<4;i++){const auto v=numbers.value[i];const auto it=find(values[i].begin(),values[i].end(),v);current[i]=it==values[i].end()?0:(int)(it-values[i].begin());labels.push_back(tr(names[i])+": "+(*lists[i])[current[i]]);}labels.push_back(tr("Colecciones"));int f=pick(tr("Opciones del manga"),labels,cursor03,"A Elegir / B Volver",titleOf(u));if(f<0||f>4)return changed;if(f==4){if(manageCollections03(u))changed=true;continue;}int c=current[f];int picked=pick(tr(names[f]),*lists[f],c,"A Elegir / B Volver",titleOf(u));if(picked>=0&&picked!=current[f]){if(writeWork03(u,(F)f,values[f][picked]))changed=true;else notice(tr(auxLowHeap03?"Memoria insuficiente":"Error de escritura"));}}return changed;}

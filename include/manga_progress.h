#pragma once
#include <string>
#include <utility>
namespace m3 {
// Menu and renderer run on the main thread. Never publish requested pages.
struct Passage15 {
 int edge=0,entry=0,zoom=-1,restoreZoom=-1,from=-1;
 bool enabled=false,fast16=false;
 void request(int direction,int page,int total,int visible){
  if(enabled && page==visible && total>0 &&
      ((direction==1&&page==total-1)||(direction==-1&&page==0)))edge=direction;
 }
};
inline Passage15 &passage15(){static Passage15 v;return v;}
inline bool usableBookmark19(int page,int savedCount,int actual){
 return actual>0 && savedCount==actual && page>=0 && page<actual;
}
// Legacy markers carry no archive digest, only file name and old count.
// A suggested expanded-index resume must not replace the original on an
// open/redraw/exit. Permit normal persistence only after explicit navigation
// and actual valid image presentation of its target. Main thread only.
struct LegacyWebpResume {
 std::string file;
 int count=0,target=-1,accepted=-1;
 void clear(){file.clear();count=0;target=accepted=-1;}
 void begin(const std::string&name,int n){clear();file=name;count=n;}
 bool matches(const char*name,int n)const{return name&&!file.empty()&&file==name&&count==n;}
 void navigated(const char*name,int from,int to,int n){
  if(matches(name,n)&&to!=from&&to>=0&&to<n){target=to;accepted=-1;}
 }
 void presented(const char*name,int index,int n,bool valid){
  if(valid&&matches(name,n)&&index==target)accepted=index;
 }
 bool maySave(const std::string&name,int index,int n)const{
  return file.empty()||name!=file||(n==count&&index>=0&&index==accepted);
 }
};
inline LegacyWebpResume& legacyWebpResume(){static LegacyWebpResume guard;return guard;}
struct Progress12 {
 std::string file;
 int page=-1,count=0;
 // The current navigation position may be an error/loading screen in Dual
 // Screen. Keep the last actually rendered image separately for persistence.
 int presentedPage=-1,presentedCount=0;
 bool hasPresented() const {return presentedPage>=0&&presentedCount==count&&presentedPage<presentedCount;}
 Progress12()=default;
 Progress12(std::string f,int p,int c):file(std::move(f)),page(p),count(c){}
 void shown(const char* name,int index,int total,bool valid=true){
  legacyWebpResume().presented(name,index,total,valid);
  if(name && file==name && index>=0 && index<total){
   page=index;count=total;
   if(presentedCount!=total){presentedPage=-1;presentedCount=0;}
   if(valid){presentedPage=index;presentedCount=total;}
  }
 }
 template<class T> void restore(T* book){
  legacyWebpResume().clear();
  if(book && book->GetFileName() && file==book->GetFileName() && passage15().entry && book->GetPageCount()>0){
   book->SetPosition(passage15().entry>0?0:book->GetPageCount()-1);
   return;
  }
  if(!book||!book->GetFileName()||file!=book->GetFileName())return;
  if(usableBookmark19(page,count,book->GetPageCount()))book->SetPosition(page);
  else if(page>=0&&page<count&&count!=book->GetPageCount()&&hasLocalWebp(book,0)){
   legacyWebpResume().begin(file,book->GetPageCount());
   // Same basename/count is an inferred old ordinal only. Even a replaced
   // archive can have this count. Never persist it until validated navigation.
   const int mapped=legacyWebp(book,page,count,0);
   if(mapped>=0&&mapped<book->GetPageCount())book->SetPosition(mapped);
  }
 }
private:
 // Book exposes the local CBZ remapper. Other callers/test doubles retain
 // the earlier exact-count-only behavior.
 template<class T> static auto hasLocalWebp(T* book,int)
   -> decltype(book->HasLocalWebpIndex()){return book->HasLocalWebpIndex();}
 template<class T> static bool hasLocalWebp(T*,long){return false;}
 template<class T> static auto legacyWebp(T* book,int p,int c,int)
   -> decltype(book->MapLegacyWebpPage(p,c)){return book->MapLegacyWebpPage(p,c);}
 template<class T> static int legacyWebp(T*,int,int,long){return -1;}
};
inline Progress12& shown12(){static Progress12 p;return p;}
inline Progress12& requested12(){static Progress12 p;return p;}
}

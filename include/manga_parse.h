// Manga3DS, adapted from manga-cli 0.8.3, MIT (LICENSES/MANGA-CLI.txt).
#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <set>
#include <cctype>
#include <cstdlib>
namespace m3 {
using namespace std;
typedef vector<string> List;
const string K="https://mangakatana.com", P="https://mangapill.com";
const string L="https://www.leercapitulo.co", I="https://inmanga.com";
const string RAPI="https://api.remanga.org", RSITE="https://remanga.org";
const string MAPI="https://api.mangalib.me", MSITE="https://mangalib.me";
const string MIMG="https://img3.cdnlibs.org", MCOVER="https://cover.cdnlibs.org";
inline bool starts(const string&s,const string&p){return s.size()>=p.size()&&s.compare(0,p.size(),p)==0;}
inline bool remangaImageHost(const string&u){
 if(!starts(u,"https://"))return false;
 size_t e=u.find('/',8);
 if(e==string::npos)e=u.size();
 string host=u.substr(8,e-8);
 return host.size()>12&&host.find(".reimg")!=string::npos;
}
inline bool mangaLibImageHost(const string&u){
 if(!starts(u,"https://"))return false;
 size_t e=u.find('/',8);
 if(e==string::npos)e=u.size();
 string host=u.substr(8,e-8);
 return host=="img3.cdnlibs.org"||host=="cover.cdnlibs.org"||host=="cover.imglib.info"||host=="img3.mangalib.me";
}
inline char providerOf(const string&u){
 if(starts(u,K))return 'K';if(starts(u,P))return 'P';
 if(starts(u,L))return 'L';if(starts(u,I))return 'I';
 if(starts(u,"https://cdn1.intomanga.com"))return 'I';
 if(starts(u,RAPI)||starts(u,RSITE)||remangaImageHost(u))return 'R';
 if(starts(u,MAPI)||starts(u,MSITE)||mangaLibImageHost(u))return 'M';
 return 0; // unknown host: never misattribute it to MangaPill
}
// Log-safe provider code: unknown hosts (0) never truncate %c log lines.
inline char providerLog(char p){ return p ? p : '?'; }
inline char providerLog(const string&u){ return providerLog(providerOf(u)); }
// Explicit provider key -> site base. providerOf() takes a full URL, so it
// must never be called with a bare provider key.
inline string baseOfProvider(char p){
 return p=='K'?K:p=='L'?L:p=='I'?I:p=='R'?RSITE:p=='M'?MSITE:p=='P'?P:P;
}
inline string base(const string&u){return baseOfProvider(providerOf(u));}
inline string providerLabel(const string&u){
 char p=providerOf(u);return p=='K'?"MangaKatana":p=='P'?"MangaPill":p=='L'?"LeerCapitulo":p=='R'?"ReManga":p=='M'?"MangaLib":p=='I'?"InManga":"Desconocido";
}
inline string providerLang(const string&u){char p=providerOf(u);return p=='K'||p=='P'?"EN":(p=='R'||p=='M')?"RU":"ES";}
inline string last(const string&s){
 size_t e=s.size();while(e>0&&s[e-1]=='/')e--;
 size_t b=s.rfind('/',e==0?0:e-1);
 return s.substr(b==string::npos?0:b+1,(b==string::npos?e:e-b-1));
}
inline string withoutSlash(const string&s){size_t e=s.size();while(e>0&&s[e-1]=='/')e--;return s.substr(0,e);}
inline string pretty(string s){replace(s.begin(),s.end(),'-',' ');return s;}
inline string normalizeNum(string n){
 if(n.find('-')!=string::npos){
  bool ok=true;bool digit=false;
  for(char c:n){if(c=='-'){if(!digit){ok=false;break;}digit=false;}else if(isdigit((unsigned char)c))digit=true;else{ok=false;break;}}
  if(ok&&digit)replace(n.begin(),n.end(),'-','.');
 }
 return n;
}
inline string remangaChapterNum(const string&u){
 string s=last(withoutSlash(u));
 size_t dash=s.rfind('-');
 if(dash==string::npos||dash==0||dash+1>=s.size())return "";
 for(size_t i=dash+1;i<s.size();++i)if(!isdigit((unsigned char)s[i]))return "";
 return s.substr(0,dash);
}
inline string remangaChapterId(const string&u){
 string s=last(withoutSlash(u));
 size_t dash=s.rfind('-');
 if(dash==string::npos||dash+1>=s.size())return "";
 for(size_t i=dash+1;i<s.size();++i)if(!isdigit((unsigned char)s[i]))return "";
 return s.substr(dash+1);
}
inline string remangaSeriesDir(const string&u){
 if(!starts(u,withoutSlash(RSITE)+"/titles/"))return "";
 string s=withoutSlash(u).substr(RSITE.size()+8);
 if(s.empty()||s.find('/')!=string::npos)return "";
 return s;
}
inline string remangaSeriesUrl(const string&dir){return string(RSITE)+"/titles/"+dir;}
inline string remangaEncode(const string&s){
 static const char*h="0123456789ABCDEF";string o;
 for(unsigned char c:s){if(isalnum(c)||c=='-'||c=='_'||c=='.'||c=='~')o+=(char)c;else{o+='%';o+=h[c>>4];o+=h[c&15];}}
 return o;
}
inline string remangaChapterUrl(const string&dir,const string&number,const string&id){
 return string(RSITE)+"/manga/"+dir+"/"+number+"-"+id;
}
inline string remangaApiUrl(const string&u){
 if(providerOf(u)!='R')return u;
 if(starts(u,withoutSlash(RSITE)+"/titles/")){
  string dir=remangaSeriesDir(u);
  if(!dir.empty())return string(RAPI)+"/api/v2/titles/"+remangaEncode(dir)+"/";
 }
 if(starts(u,withoutSlash(RSITE)+"/manga/")){
  string id=remangaChapterId(u);
  if(!id.empty())return string(RAPI)+"/api/v2/titles/chapters/"+id+"/";
 }
 return u;
}
inline string mangaLibSeriesSlug(const string&u){
 if(!starts(u,withoutSlash(MSITE)+"/manga/"))return "";
 string s=withoutSlash(u).substr(MSITE.size()+7);
 if(s.empty()||s.size()>160||s.find('/')!=string::npos)return "";
 for(char c:s)if(!(isalnum((unsigned char)c)||c=='-'||c=='_'||c=='.'||c=='%'))return "";
 return s;
}
inline string mangaLibSeriesUrl(const string&slug){return string(MSITE)+"/manga/"+slug;}
inline string mangaLibChapterTail(const string&u){
 if(!starts(u,withoutSlash(MSITE)+"/manga/"))return "";
 string s=withoutSlash(u).substr(MSITE.size()+7);
 size_t slash=s.find('/');
 if(slash==string::npos||s.find('/',slash+1)!=string::npos)return "";
 return s.substr(slash+1);
}
inline string mangaLibChapterVolume(const string&u){
 string t=mangaLibChapterTail(u);size_t d=t.find('-');
 return d==string::npos?"":t.substr(0,d);
}
inline string mangaLibChapterNum(const string&u){
 string t=mangaLibChapterTail(u);size_t d=t.find('-');
 return d==string::npos||d+1>=t.size()?"":t.substr(d+1);
}
inline string mangaLibChapterUrl(const string&slug,const string&volume,const string&number){
 return string(MSITE)+"/manga/"+slug+"/"+volume+"-"+number;
}
inline string mangaLibApiUrl(const string&u){
 if(providerOf(u)!='M')return u;
 if(!starts(u,withoutSlash(MSITE)+"/manga/"))return u;
 string rest=withoutSlash(u).substr(MSITE.size()+7);
 size_t slash=rest.find('/');
 if(slash==string::npos){
  if(rest.empty())return u;
  return string(MAPI)+"/api/manga/"+remangaEncode(rest);
 }
 string slug=rest.substr(0,slash),tail=rest.substr(slash+1);
 if(slug.empty()||tail.empty()||tail.find('/')!=string::npos)return u;
 size_t d=tail.find('-');
 if(d==string::npos||d==0||d+1>=tail.size())return u;
 string vol=tail.substr(0,d),numr=tail.substr(d+1);
 return string(MAPI)+"/api/manga/"+remangaEncode(slug)+"/chapter?volume="+remangaEncode(vol)+"&number="+remangaEncode(numr);
}
inline string providerApiUrl(const string&u){return mangaLibApiUrl(remangaApiUrl(u));}
inline string num(const string&u){
 char p=providerOf(u);
 if(p=='M'&&starts(u,withoutSlash(MSITE)+"/manga/")){
  string n=mangaLibChapterNum(u);
  if(!n.empty())return n;
 }
 if(p=='R'&&starts(u,withoutSlash(RSITE)+"/manga/")){
  string n=remangaChapterNum(u);
  return n.empty()?remangaChapterId(u):n;
 }
 if(p=='L'){
  string s=last(u);
  return s;
 }
 if(p=='I'){
  string s=withoutSlash(u);
  size_t at=s.find("/ver/manga/");
  if(at==string::npos)return "";
  string rest=s.substr(at+11);
  size_t a=rest.find('/'),b=a==string::npos?string::npos:rest.find('/',a+1);
  if(a==string::npos||b==string::npos)return "";
  return normalizeNum(rest.substr(a+1,b-a-1));
 }
 string s=last(withoutSlash(u));
 auto q=s.rfind("-chapter-");
 if(q!=string::npos)return s.substr(q+9);
 if(p=='K'&&starts(s,"c"))return s.substr(1);
 return s;
}
inline void sub(string &s,const string &a,const string &b){
 if(a.empty())return;
 size_t from=0,i=s.find(a,0);
 if(i==string::npos)return;
 string out;out.reserve(s.size()+16);
 while(i!=string::npos){out.append(s,from,i-from);out+=b;from=i+a.size();i=s.find(a,from);}
 out.append(s,from,string::npos);s.swap(out);
}
inline string jsonEscape(const string&s){
 string o;o.reserve(s.size()+8);
 static const char*h="0123456789abcdef";
 for(unsigned char c:s){
  if(c=='"'||c=='\\'){o+='\\';o+=(char)c;}
  else if(c=='\b')o+="\\b";
  else if(c=='\f')o+="\\f";
  else if(c=='\n')o+="\\n";
  else if(c=='\r')o+="\\r";
  else if(c=='\t')o+="\\t";
  else if(c<0x20){o+="\\u00";o+=h[c>>4];o+=h[c&15];}
  else o+=(char)c;
 }
 return o;
}
inline bool htmlSpace(char c){return c==' '||c=='\t'||c=='\r'||c=='\n'||c=='\f';}
inline bool asciiIeq(char a,char b){return tolower((unsigned char)a)==tolower((unsigned char)b);}
inline bool startsI(const string&t,size_t at,const string&name){
 if(at+name.size()>t.size())return false;
 for(size_t k=0;k<name.size();k++)if(!asciiIeq(t[at+k],name[k]))return false;
 return true;
}
inline string attr(const string&t,string name){
 if(name.empty())return "";
 size_t at=0;
 while(at<t.size()){
  while(at<t.size()&&tolower((unsigned char)t[at])!=tolower((unsigned char)name[0]))at++;
  if(at>=t.size())return "";
  const bool boundary=at==0||htmlSpace(t[at-1])||t[at-1]=='<';
  if(!boundary||!startsI(t,at,name)){at++;continue;}
  size_t j=at+name.size();
  while(j<t.size()&&htmlSpace(t[j]))j++;
  if(j>=t.size()||t[j]!='='){at=j;continue;}
  j++;
  while(j<t.size()&&htmlSpace(t[j]))j++;
  if(j>=t.size()||(t[j]!='\''&&t[j]!='"')){at=j;continue;}
  const char q=t[j++];
  const size_t end=t.find(q,j);
  if(end==string::npos)return "";
  string v=t.substr(j,end-j);
  sub(v,"&quot;","\"");sub(v,"&#039;","'");sub(v,"&#39;","'");
  sub(v,"&lt;","<");sub(v,"&gt;",">");sub(v,"&amp;","&");
  return v;
 }
 return "";
}
inline size_t tagEnd(const string&html,size_t from){
 char quote=0;
 for(size_t i=from;i<html.size();i++){
  const char c=html[i];
  if(quote){if(c==quote)quote=0;}
  else if(c=='"'||c=='\'')quote=c;
  else if(c=='>')return i;
 }
 return string::npos;
}
inline List splitPath(const string&s){
 List v;size_t i=0;
 while(i<s.size()){
  while(i<s.size()&&s[i]=='/')i++;
  if(i>=s.size())break;
  size_t j=s.find('/',i);if(j==string::npos)j=s.size();
  v.push_back(s.substr(i,j-i));i=j;
 }
 return v;
}
inline bool allowedPathChar(char c){return isalnum((unsigned char)c)||c=='-'||c=='_'||c=='.'||c=='%';}
inline bool series(string u,string b){
 u=withoutSlash(u);if(u.size()>480)return false;
 if(b==K){
  if(!starts(u,K+"/manga/"))return false;
  string s=u.substr(K.size()+7);
  if(s.empty()||s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._/%%")!=string::npos)return false;
  return s.find('/')==string::npos&&s.find('.')!=string::npos;
 }
 if(b==P){
  if(!starts(u,P+"/manga/"))return false;
  string s=u.substr(P.size()+7);
  if(s.empty()||s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._/%%")!=string::npos)return false;
  return isdigit((unsigned char)s[0])&&count(s.begin(),s.end(),'/')==1;
 }
 if(b==L){
  if(!starts(u,L+"/manga/"))return false;
  string s=u.substr(L.size()+7);
  auto p=splitPath(s);
  if(p.size()!=2||p[0].size()<6||p[0].size()>16||p[1].empty()||p[1].size()>120)return false;
  for(char c:p[0])if(!isalnum((unsigned char)c))return false;
  for(char c:p[1])if(!allowedPathChar(c))return false;
  return true;
 }
 if(b==I){
  if(!starts(u,I+"/ver/manga/"))return false;
  string s=u.substr(I.size()+11);
  auto p=splitPath(s);
  if(p.size()!=2||p[0].empty()||p[0].size()>120||p[1].size()<16||p[1].size()>48)return false;
  for(char c:p[0])if(!(isalnum((unsigned char)c)||c=='-'||c=='_'||c=='.'||c=='%'))return false;
  for(char c:p[1])if(!(isalnum((unsigned char)c)||c=='-'))return false;
  return true;
 }
 if(b==RSITE){
  if(!starts(u,RSITE+"/titles/"))return false;
  string s=u.substr(RSITE.size()+8);
  if(s.empty()||s.size()>160||s.find('/')!=string::npos)return false;
  for(char c:s)if(!(isalnum((unsigned char)c)||c=='-'||c=='_'||c=='.'||c=='%'||c=='<'||c=='>'))return false;
  return true;
 }
 if(b==MSITE){
  if(!starts(u,MSITE+"/manga/"))return false;
  string s=u.substr(MSITE.size()+7);
  if(s.empty()||s.size()>160||s.find('/')!=string::npos)return false;
  for(char c:s)if(!(isalnum((unsigned char)c)||c=='-'||c=='_'||c=='.'||c=='%'))return false;
  return true;
 }
 return false;
}
inline string seriesIdSlug(const string&parent){
 char p=providerOf(parent);
 string u=withoutSlash(parent);
 if(p=='R'&&starts(u,RSITE+"/titles/"))return remangaSeriesDir(u);
 if(p=='M'&&starts(u,MSITE+"/manga/"))return mangaLibSeriesSlug(u);
 if(p=='L'&&starts(u,L+"/manga/")){auto v=splitPath(u.substr(L.size()+7));if(v.size()==2)return v[0]+"/"+v[1];}
 if(p=='I'&&starts(u,I+"/ver/manga/")){auto v=splitPath(u.substr(I.size()+11));if(v.size()==2)return v[0];}
 return "";
}
inline bool chapterOf(string u,string parent){
 char p=providerOf(parent);
 u=withoutSlash(u);
 if(p=='L'){
  if(!starts(u,L+"/leer/"))return false;
  auto v=splitPath(u.substr(L.size()+6));
  string id=seriesIdSlug(parent);
  if(v.size()!=3||id.empty()||id!=v[0]+"/"+v[1])return false;
  const string&n=v[2];
  if(n.empty()||n.size()>18||n.front()=='.'||n.back()=='.')return false;
  bool dot=false;
  for(char c:n){if(isdigit((unsigned char)c))continue;if(c=='.'&&!dot){dot=true;continue;}return false;}
  return true;
 }
 if(p=='I'){
  if(!starts(u,I+"/ver/manga/"))return false;
  auto v=splitPath(u.substr(I.size()+11));
  auto pp=splitPath(withoutSlash(parent).substr(I.size()+11));
  if(v.size()!=3||pp.size()!=2||v[0]!=pp[0]||v[2].size()<16)return false;
  return true;
 }
 if(p=='K'){
  if(!starts(parent,K+"/manga/"))return false;
  return starts(u,withoutSlash(parent)+"/c")&&u.size()>withoutSlash(parent).size()+2&&isdigit((unsigned char)u[withoutSlash(parent).size()+2]);
 }
 if(p=='P'){
  if(!starts(parent,P+"/manga/"))return false;
  string s=parent.substr(P.size()+7);
  const size_t slash=s.find('/');
  if(slash!=string::npos)s.resize(slash);
  return starts(u,P+"/chapters/"+s+"-");
 }
 if(p=='M'){
  if(!starts(parent,MSITE+"/manga/")||!starts(u,MSITE+"/manga/"))return false;
  auto pp=splitPath(withoutSlash(parent).substr(MSITE.size()+7));
  auto vv=splitPath(withoutSlash(u).substr(MSITE.size()+7));
  if(pp.size()!=1||vv.size()!=2||pp[0].empty()||vv[0]!=pp[0])return false;
  string tail=vv[1];size_t d=tail.find('-');
  if(d==string::npos||d==0||d+1>=tail.size())return false;
  string vol=tail.substr(0,d),n=tail.substr(d+1);
  if(vol.size()>12||n.size()>24)return false;
  for(char c:vol)if(!(isdigit((unsigned char)c)||c=='.'))return false;
  for(char c:n)if(!(isdigit((unsigned char)c)||c=='.'||c=='_'))return false;
  return true;
 }
 if(p=='R'){
  if(!starts(parent,RSITE+"/titles/")||!starts(u,RSITE+"/manga/"))return false;
  auto pp=splitPath(withoutSlash(parent).substr(RSITE.size()+8));
  auto vv=splitPath(withoutSlash(u).substr(RSITE.size()+7));
  if(pp.size()!=1||vv.size()!=2||pp[0].empty()||vv[0]!=pp[0])return false;
  string n=remangaChapterNum(u),id=remangaChapterId(u);
  if(n.empty()||id.empty()||n.size()>24)return false;
  for(char c:n)if(!(isalnum((unsigned char)c)||c=='.'||c=='-'||c=='_'))return false;
  return true;
 }
 return false;
}
inline List links(const string&html,string b,string parent=""){
 List out;set<string>seen;
 size_t i=0;
 while((i=html.find("href",i))!=string::npos && out.size()<4000){
  const size_t start=i;
  i+=4;
  if(start>0&&!htmlSpace(html[start-1])&&html[start-1]!='<')continue;
  while(i<html.size()&&htmlSpace(html[i]))i++;
  if(i>=html.size()||html[i]!='=')continue;
  i++;
  while(i<html.size()&&htmlSpace(html[i]))i++;
  if(i>=html.size())break;
  char q=html[i];if(q!='"'&&q!='\'')continue;
  i++;
  auto j=html.find(q,i);if(j==string::npos)break;
  string u=html.substr(i,j-i);i=j+1;
  if(starts(u,"/"))u=b+u;
  if(b==L){
   u=withoutSlash(u)+"/";
  }else{
   u=withoutSlash(u);
  }
  if(u.size()>512||u.find_first_of("\t\r\n?# ")!=string::npos)continue;
  bool ok=parent.empty()?series(u,b):chapterOf(u,parent);
  if(parent.empty()&&b==L&&ok)u=withoutSlash(u)+"/";
  if(ok&&seen.insert(u).second)out.push_back(u);
 }
 if(!parent.empty())stable_sort(out.begin(),out.end(),[](const string&a,const string&b){return atof(num(a).c_str())<atof(num(b).c_str());});
 return out;
}
inline List pages(string html,string b){
 List v;set<string>seen;
 auto add=[&](string u){
  if(starts(u,"//"))u="https:"+u;
  if(starts(u,"/"))u=b+u;
  if(starts(u,"https://")&&u.size()<2048&&u.find_first_of("\r\n\t ")==string::npos&&seen.insert(u).second)v.push_back(u);
 };
 size_t i=0;
 if(b==L){
  size_t at=html.find("lcPages");
  if(at==string::npos)return v;
  size_t limit=html.size();
  size_t endsec=html.find("</section",at);
  if(endsec!=string::npos&&endsec>at)limit=endsec;
  while((i=html.find("<img",at))!=string::npos&&i<limit&&v.size()<1200){
   auto j=tagEnd(html,i);if(j==string::npos)break;
   string t=html.substr(i,j-i);i=j+1;at=i;
   string u=attr(t,"data-src");if(u.empty())u=attr(t,"data-lazy-src");
   if(u.empty()){
    if(attr(t,"data-index").empty()&&attr(t,"alt").find("pagina")==string::npos)continue;
    u=attr(t,"src");
   }
   if(starts(u,"data:")||u.empty())continue;
   add(u);
  }
  return v;
 }
 if(b==I)return v;
 if(b==P){
  while((i=html.find("<img",i))!=string::npos){
   auto j=tagEnd(html,i);if(j==string::npos)break;
   string t=html.substr(i,j-i);i=j+1;
   if(attr(t,"class").find("js-page")==string::npos&&attr(t,"alt").find("Page ")==string::npos)continue;
   // Lazy-loading tags can carry a data URI or a placeholder in src while
   // the actual page lives in a later attribute or in data-srcset. Reject
   // unusable candidates before choosing, rather than silently dropping a page.
   auto pageUrl=[&](string u)->string{
    size_t first=0,last=u.size();
    while(first<last&&htmlSpace(u[first]))++first;
    while(last>first&&htmlSpace(u[last-1]))--last;
    u=u.substr(first,last-first);
    if(starts(u,"//"))u="https:"+u;
    if(starts(u,"/"))u=b+u;
    return starts(u,"https://")&&u.size()<2048&&
      u.find_first_of("\r\n\t ")==string::npos?u:string();
   };
   auto firstSrcset=[&](const string&set)->string{
    // Preserve the existing first-variant policy, but ignore leading and
    // repeated whitespace and unusable candidates.
    size_t pos=0;
    while(pos<set.size()){
     while(pos<set.size()&&(htmlSpace(set[pos])||set[pos]==','))++pos;
     if(pos==set.size())break;
     size_t end=pos;
     while(end<set.size()&&!htmlSpace(set[end])&&set[end]!=',')++end;
     string u=pageUrl(set.substr(pos,end-pos));
     if(!u.empty())return u;
     size_t next=set.find(',',end);
     if(next==string::npos)break;
     pos=next+1;
    }
    return {};
   };
   string u;
   for(auto key:{"data-src","data-original","data-lazy-src","data-url","data-echo"}){
    u=pageUrl(attr(t,key));if(!u.empty())break;
   }
   if(u.empty())u=firstSrcset(attr(t,"data-srcset"));
   if(u.empty())u=pageUrl(attr(t,"src"));
   if(u.empty())u=firstSrcset(attr(t,"srcset"));
   add(u);
  }
 }else{
  sub(html,"\\/","/");sub(html,"\\u002F","/");sub(html,"\\u002f","/");
  i=html.find("thzq");if(i==string::npos)return v;
  i=html.find('[',i);if(i==string::npos)return v;
  auto end=html.find(']',i);if(end==string::npos)return v;
  while((i=html.find_first_of("\"'",i))<end){
   auto j=html.find(html[i],i+1);if(j>=end)break;
   add(html.substr(i+1,j-i-1));i=j+1;
  }
 }
 return v;
}
inline string inmangaVar(const string&html,const string&name){
 string key="var "+name;size_t at=0;
 while((at=html.find(key,at))!=string::npos){
  size_t j=at+key.size();
  if(j<html.size()&&(isalnum((unsigned char)html[j])||html[j]=='_')){at=j;continue;}
  while(j<html.size()&&htmlSpace(html[j]))j++;
  if(j>=html.size()||html[j]!='='){at=j;continue;}
  j++;
  while(j<html.size()&&htmlSpace(html[j]))j++;
  if(j>=html.size()||(html[j]!='\''&&html[j]!='"')){at=j;continue;}
  char q=html[j++];
  size_t e=html.find(q,j);if(e==string::npos)return "";
  return html.substr(j,e-j);
 }
 return "";
}
inline string jsonField(const string&s,size_t from,const string&name,size_t*posOut=nullptr){
 string key="\""+name+"\"";
 size_t p=s.find(key,from);if(p==string::npos)return "";
 p+=key.size();while(p<s.size()&&(s[p]==' '||s[p]==':'))p++;
 if(p>=s.size())return "";
 if(s[p]=='"'){p++;size_t e=p;while(e<s.size()&&s[e]!='"'){if(s[e]=='\\'&&e+1<s.size())e+=2;else e++;}if(posOut)*posOut=e;return s.substr(p,e-p);}
 size_t e=p;while(e<s.size()&&s[e]!=','&&s[e]!='}'&&s[e]!=']')e++;
 if(posOut)*posOut=e;return s.substr(p,e-p);
}
inline List inmangaChapters(const string&raw,const string&parent){
 List out;
 string name=seriesIdSlug(parent);
 if(name.empty())return out;
 string s=raw;sub(s,"\\\"","\"");sub(s,"\\/","/");
 // The API returns {"data":"{...json...}"}; escaped JSON is unwrapped above.
 size_t pos=0;
 struct Row{string id,friendly;};
 vector<Row> rows;
 while((pos=s.find("\"Identification\"",pos))!=string::npos){
  size_t p1=pos,p2=pos;
  string id=jsonField(s,pos,"Identification",&p1);
  size_t next=s.find("\"Identification\"",p1);
  string fr=jsonField(s,p1,"FriendlyChapterNumberUrl",&p2);
  if(fr.empty()&&next!=string::npos&&next<p1+400)fr=jsonField(s,next,"FriendlyChapterNumberUrl",&p2);
  if(!id.empty()&&id.size()>=16&&!fr.empty()){
   bool dup=false;for(auto&r:rows)if(r.id==id)dup=true;
   if(!dup)rows.push_back({id,fr});
   pos=(next!=string::npos&&next>p1)?next:p2;
  }else pos=p1+1;
 }
 sort(rows.begin(),rows.end(),[](const Row&a,const Row&b){return atof(normalizeNum(a.friendly).c_str())<atof(normalizeNum(b.friendly).c_str());});
 set<string>seen;
 for(auto&r:rows){
  string u=I+"/ver/manga/"+name+"/"+r.friendly+"/"+r.id;
  if(seen.insert(u).second)out.push_back(u);
 }
 return out;
}
inline const string inmangaChapterId(const string&chapter){
 return last(withoutSlash(chapter));
}
inline string inmangaControlsUrl(const string&chapter){
 return I+"/chapter/chapterIndexControls?identification="+inmangaChapterId(chapter);
}
inline bool inmangaChapterUrl(const string&u){
 const string clean=withoutSlash(u);
 if(!starts(clean,I+"/ver/manga/"))return false;
 auto v=splitPath(clean.substr(I.size()+11));
 return v.size()==3&&v[2].size()>=16;
}
inline List inmangaPageUrls(string controls,const string&chapterHtml,const string&chapter){
 string mid=inmangaVar(chapterHtml,"mid"),cid=inmangaVar(chapterHtml,"cid");
 if(cid.empty())cid=last(withoutSlash(chapter));
 if(mid.empty()||cid.empty())return {};
 for(char&c:cid)c=tolower((unsigned char)c);
 List out;set<string>seen;
 size_t at=controls.find("id=\"PageList\"");
 if(at==string::npos)at=controls.find("PageList");
 if(at==string::npos)return {};
 if(at!=string::npos){
  size_t gt=controls.find('>',at);
  size_t close=controls.find("</select",gt==string::npos?at:gt);
  if(gt==string::npos||close==string::npos)return {};
  controls=controls.substr(gt+1,close-gt-1);at=0;
 }
 while((at=controls.find("<option",at))!=string::npos&&out.size()<1200){
  size_t e=tagEnd(controls,at);if(e==string::npos)break;
  string tag=controls.substr(at,e-at);at=e+1;
  string v=attr(tag,"value");
  if(v.size()<16||v.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-")!=string::npos)continue;
  string u="https://cdn1.intomanga.com/i/m/"+mid+"/c/"+cid+"/o/"+v+".jpg";
  if(seen.insert(u).second)out.push_back(u);
 }
 return out;
}
}

#include "manga_collections.h"
#include "collold.h"
#include <cassert>
#include <random>
#include <iostream>
using namespace std;using namespace m3;
static size_t workCases=0,collCases=0;
static void work(const string&raw){
 wpold::Store a;workprefs::Store b;const string seed="https://seed.1";a.values[{seed,wpold::Field::Status}]={0,42,seed};a.seq=42;b.values[{seed,workprefs::Field::Status}]={0,42,seed};b.seq=42;
 bool x=wpold::Parse(raw,a),y=workprefs::Parse(raw,b);assert(x==y);assert(wpold::Serialize(a)==workprefs::Serialize(b)&&a.seq==b.seq);++workCases;
}
static void coll(const string&raw){
 collold::Store a;collections::Store b;a.lists.emplace_back(1,"seed");b.lists.emplace_back(1,"seed");
 bool x=collold::Parse(raw,a),y=collections::Parse(raw,b);assert(x==y);assert(collold::Serialize(a)==collections::Serialize(b));++collCases;
}
int main(){
 mt19937 rng(1723);
 const string u="https://mangakatana.com/manga/fixture.1";
 vector<string> ws={"","M3WORK\t2\n","M3WORK\t2\n"+u+"\t1\t2\t1\t"+u+"\n"};
 vector<string> cs={"","M3COLL\t1\n","M3COLL\t1\nL\t1\tList\nR\t1\t"+u+"\n"};
 for(auto x:{"0","1","2","3","4","5","-1","","18446744073709551615","18446744073709551616","00000000000000000001","000000000000000000001","+1","-2","\r"})for(auto y:{"0","1","2","3","6","7","-1","","18446744073709551615"}){
  ws.push_back("M3WORK\t2\n"+u+"\t"+x+"\t"+y+"\t1\t"+u+"\n");
  ws.push_back("M3WORK\t2\n"+u+"\t1\t2\t"+x+"\t"+u+"\n");
  cs.push_back("M3COLL\t1\nL\t"+string(x)+"\tList\nR\t"+y+"\t"+u+"\n");
 }
 for(int n:{0,1,7,8,9,511,512,513,1088,1089}){
  string r="https://";r+=string(n,'x');ws.push_back("M3WORK\t2\n"+r+"\t0\t1\t1\t"+u+"\n");cs.push_back("M3COLL\t1\nL\t1\tList\nR\t1\t"+r+"\n");
 }
 for(auto&r:ws)work(r);for(auto&r:cs)coll(r);
 string alphabet="\t\n\r 0123456789-+xyz:/";alphabet.push_back('\0');
 auto mutate=[&](string v){for(int j=0,n=1+rng()%5;j<n;++j){size_t at=rng()%(v.size()+1);char c=alphabet[rng()%alphabet.size()];int op=rng()%3;if(op==0&&at<v.size())v[at]=c;else if(op==1&&at<v.size())v.erase(at,1);else v.insert(at,1,c);}return v;};
 for(int t=0;t<15000;++t){work(mutate(ws[rng()%ws.size()]));coll(mutate(cs[rng()%cs.size()]));}
 for(int trial=0;trial<40;++trial){workprefs::Store w;collections::Store c;for(int i=1,n=rng()%13;i<=n;++i)c.lists.emplace_back(i,"List "+to_string(i));
  for(int j=0,n=rng()%520;j<n;++j){string r="https://mangakatana.com/manga/"+to_string(j)+string(rng()%150,'q');int f=rng()%4,val=f==2?2+rng()%5:rng()%2;if(rng()%4==0)val=-1;uint64_t seq=rng()+1;w.values[{r,(workprefs::Field)f}]={val,seq,r};if(!c.lists.empty()&&collections::Count(c)<512)c.lists[rng()%c.lists.size()].refs.push_back(r);}
  string a=workprefs::Serialize(w),b=collections::Serialize(c);work(a);coll(b);work(mutate(a));coll(mutate(b));
 }
 cout<<"PASS "<<workCases<<" work and "<<collCases<<" collection parse differential cases (valid, malformed, bounds, binary mutations, unchanged failure state)"<<endl;
}

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#include <utility>
using namespace std;
using List=vector<string>;using u64=uint64_t;
struct FakeSession {
 string parent;List chapters;int pos=0;bool single=false,direct=false,returnHome=false;
 string recentFullParent;List recentFullIndex;
} session;
string legacyParent15;
bool cancel=false,stop=false,netOk=true,netCancel=false;int calls=0,painted=0,finished=0;
List fresh;map<string,List> storage;
const string parent="https://source/series/a",other="https://source/series/b";
const string c1=parent+"/1",c2=parent+"/2",c3=parent+"/3";
namespace manga_reader {struct Options {u64 returning=1;void finishReturn(){++finished;returning=0;}};Options& options(){static Options o;return o;}}
string base(string){return "https://source";}
bool series(const string&s,const string&){return s==parent||s==other;}
string idof(string s){return s;}
List load(string s){return storage[s];}
bool validDirect(const string&p,const List& ref){return ref.size()==3&&ref[0]==p&&ref[1]=="exact.cbz"&&ref[2]==c2;}
List links(const string&html,const string&,const string&p){
 size_t a=html.find("'"),b=html.find("'",a+1);
 if(a==string::npos||b==string::npos)return {};
 string url=html.substr(a+1,b-a-1);
 return url.find(p+"/")==0?List{url}:List{};
}
string titleOf(string s){return s;}
void display(string,List,int,string,string){++painted;}
u64 osGetTime(){return 100;}
struct Network{
 bool get(string url,string&html,string,void*,long timeout,u64 deadline){
  ++calls;assert(url==parent&&timeout==6&&deadline==6100);assert(painted&&finished);
  cancel=netCancel;html="response";return netOk;
 }
};
List fetchChapters(Network&,const string&p,const string&,u64 deadline,long timeout){assert(p==parent&&deadline==6100&&timeout==6);return fresh;}
#include "resume-under-test.inc"
void reset(){
 session=FakeSession();session.parent=parent;session.chapters={c2};session.single=true;session.returnHome=true;
 legacyParent15.clear();cancel=stop=netCancel=false;netOk=true;calls=painted=finished=0;storage.clear();fresh.clear();manga_reader::options().returning=1;
}
void grid(){assert(!session.single&&!session.returnHome&&!session.direct&&session.chapters==List({c1,c2,c3})&&session.pos==1);}
int main(){
 reset();manga_reader::options().returning=0;restoreResumeGrid("");assert(calls==0&&session.single);
 reset();session.direct=true;restoreResumeGrid("");assert(calls==0&&session.single);
 reset();session.recentFullParent=parent;session.recentFullIndex={c1,c2,c3};restoreResumeGrid("");grid();assert(calls==0&&session.recentFullIndex.empty());
 reset();storage["index15"+parent]={parent,c1,c2,c3};restoreResumeGrid("");grid();assert(calls==0);
 reset();storage["index15"+parent]={other,c1,c2};fresh={c1,c2,c3};restoreResumeGrid("");grid();assert(calls==1&&finished==1);
 reset();storage["index15"+parent]={parent,other+"/2",c2};fresh={c1,c2,c3};restoreResumeGrid("");grid();assert(calls==1);
 reset();fresh={c1,c3};restoreResumeGrid("");assert(calls==1&&session.single&&session.chapters==List({c2}));
 reset();netOk=false;restoreResumeGrid("");assert(calls==1&&session.single&&session.chapters==List({c2}));
 reset();netCancel=true;fresh={c1,c2,c3};restoreResumeGrid("");assert(calls==1&&session.single&&session.chapters==List({c2})&&!cancel);
 reset();session.chapters={c1,c2,c3};session.pos=1;session.single=false;restoreResumeGrid("");grid();assert(calls==0);
 reset();legacyParent15=parent;storage["refexact.cbz"]={parent,c2};storage["index15"+parent]={parent,c1,c2,c3};restoreResumeGrid("exact.cbz");grid();assert(calls==0);
 reset();legacyParent15=parent;session.parent=other;session.chapters={other+"/2"};restoreResumeGrid("unknown.cbz");assert(calls==0&&session.chapters.empty());
 puts("PASS 12 Resume return cases: no delay on open, exact cache, provider identity, cancel/failure, legacy local reference");
}

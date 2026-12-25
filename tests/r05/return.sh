#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
python3 - "$d" <<'PY'
from pathlib import Path
import sys
s=Path('source/manga.cpp').read_text()
a=s.index(' if(p.page>=0){',s.index('std::string MangaMenuEx('))
b=s.index(' p=Progress12();',a)
Path(sys.argv[1]+'/mark.inc').write_text(s[a:b])
PY
cat > "$d/test.cpp" <<'CPP'
#include "manga_reader_options.h"
#include <cassert>
#include <ctime>
#include <vector>
#include <string>
using namespace std;
namespace audit19{void readerLog(const char*,int,const char*,...){int n=0;(void)n;}}
using List=vector<string>;
string pendingKey05,autoTarget15;List pendingMark05,disk;
string deferredKey;List deferredMark;
vector<string> order;int saves=0,errors=0,deferred=0;
bool ok=true;
struct Page{int page,count;string file;}p{3,33,"online"};
string idof(string s){return s;}
string pendingLogParent21,pendingLogChapter21;int pendingLogPage21=0,pendingLogCount21=0;
struct{string parent;int pos=-1;vector<string> chapters;}session;
string chapterForOnlineFile(const string&,const List&,int,const string&,const string&){return "";}
bool recordLogical(const string&,const string&,int,int,const char*){return true;}
unsigned long long osGetTime(){return 100;}
unsigned long long progressNow(){return (unsigned long long)time(nullptr)*1000ull+osGetTime()%1000ull;}
void notice(const char*){++errors;}
List load(string){return disk;}
bool save(string,const List&v){assert(order.size()>=1&&order[0]=="paint");++saves;if(ok)disk=v;return ok;}
// Post-fix contract: the return callback stages the snapshot and hands it to
// the deferred writer instead of writing synchronously in the main thread.
void deferReturnPersist15(){
 deferredKey.swap(pendingKey05);deferredMark.swap(pendingMark05);
 order.push_back("defer");++deferred;
}
void stage(){
 bool transition=false;
#include "mark.inc"
}
int main(){
 auto &o=manga_reader::options();
 o.returning=30;o.afterPaint=[](){order.push_back("paint");};stage();
 assert(saves==0 && pendingMark05[1]=="3" && o.saveMark!=nullptr);
 o.finishReturn();o.finishReturn();
 assert(deferred==1 && deferredKey=="pageonline" && deferredMark[1]=="3");
 assert(saves==0 && order.size()==2 && order[0]=="paint" && order[1]=="defer");
 p.page=6;o.returning=43;stage();o.finishReturn();
 assert(deferred==2 && deferredMark[1]=="6" && saves==0);
 assert(errors==0);
}
CPP
g++ -std=gnu++11 -fno-exceptions -fno-rtti -Iinclude "$d/test.cpp" -o "$d/return"
"$d/return"
echo 'PASS staged bookmark handed to deferred writer after paint (no main-thread SD write)'

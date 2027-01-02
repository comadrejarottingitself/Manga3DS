#include "manga_shared_progress.h"
#include <cassert>
#include <cstdio>
using namespace m3;using namespace std;
static prog::Record record(string work,string chapter,int page,unsigned long long stamp,string evidence="bookmark"){
 prog::Record r;r.workKey=std::move(work);r.chapterUrl=std::move(chapter);r.provider='K';r.file="Online - fixture.cbz";r.page=page;r.count=10;r.stamp=stamp;r.evidence=std::move(evidence);return r;
}
int main(){
 const string c=K+"/manga/migration.42/c1",alias=K+"/manga/migration-alias.43/c1";
 const auto x=record("old",c,2,100),y=record("new",c,3,100),u=record("unaffected",c,1,55),v=record("unaffected",c,2,55);
 vector<prog::Record> r={x,u,y,v,x,record("old",alias,4,50)};
 assert(prog::MigrateWorkKeys(r,{{"old","new"}})==3&&r.size()==5);
 auto lookup=prog::FindLatest(r,"new",chap::Parse(c));assert(!lookup.found&&lookup.ambiguous);
 assert(r[1].workKey=="unaffected"&&r[1].page==1&&r[3].workKey=="unaffected"&&r[3].page==2);
 assert(r.back().chapterUrl==alias&&r.back().page==4);
 const string same=prog::Serialize(r);assert(prog::MigrateWorkKeys(r,{{"old","new"}})==0&&same==prog::Serialize(r));
 vector<prog::Record> newest={record("old",c,1,100),record("new",c,2,200),record("old",c,3,200),record("old",c,4,300)};
 assert(prog::MigrateWorkKeys(newest,{{"old","new"}})==3&&newest.size()==1&&newest[0].page==4);
 // Known different volumes and unknown volume are not collapsed by alias comparison.
 vector<prog::Record> aliases={record("old",K+"/manga/migration.42/c1",1,100),record("old",K+"/manga/migration-alias.43/c1",2,100)};
 assert(prog::MigrateWorkKeys(aliases,{{"old","new"}})==2&&aliases.size()==2);
 assert(prog::FindLatest(aliases,"new",chap::Parse(c)).ambiguous);
 // Newer evidence resolves older ties. Older rows after the best must not
 // make the selected record ambiguous; equal new evidence must.
 auto selected=aliases;
 prog::Upsert(selected,record("new",c,5,200));
 assert(selected.size()==2&&selected[1].chapterUrl==alias&&selected[1].page==2);
 auto latest=prog::FindLatest(selected,"new",chap::Parse(c));assert(latest.found&&latest.rec.page==5);
 selected.push_back(record("new",alias,6,200));
 assert(prog::FindLatest(selected,"new",chap::Parse(c)).ambiguous);
 prog::Upsert(selected,record("new",c,5,300));
 latest=prog::FindLatest(selected,"new",chap::Parse(c));assert(latest.found&&latest.rec.page==5);
 // Earlier conflict must not poison a later unequivocal row.
 std::reverse(selected.begin(),selected.end());
 latest=prog::FindLatest(selected,"new",chap::Parse(c));assert(latest.found&&latest.rec.stamp==300);
 printf("PASS equal-stamp conflict retained, exact duplicates removed, unrelated/alias records intact, newest exact URL and idempotence\n");
}

#include "formats/cbz/cbz_archive.h"
#include "formats/cbz/cbz_decode.h"
#include "formats/cbz/cbz_legacy_progress.h"
#include "manga_progress.h"
#include <cassert>
#include <cstdio>
#include <vector>
#include <string>
#include <fstream>
#include <iterator>
#if defined(__3DS__)
#include <3ds.h>
#endif
using namespace std;
#if defined(QA_BASELINE) || !defined(M3_COVER_CODECS)
static constexpr bool supportsWebp=false;
#else
static constexpr bool supportsWebp=true;
#endif
static vector<unsigned char> readFile(const string&p){ifstream in(p,ios::binary);assert(in.good());return {istreambuf_iterator<char>(in),istreambuf_iterator<char>()};}
static void chapter(FILE*log,const string&dir,const string&name,const vector<string>&expected){
 CbzArchiveReader reader;vector<CbzPageEntry> list;const string path=dir+name;
 bool ok=reader.Index(path,&list);assert(ok==!expected.empty());assert(list.size()==expected.size());
 fprintf(log,"%s count=%zu ok=%d\n",name.c_str(),list.size(),ok);fflush(log);
 fz_context*ctx=nullptr;
 for(size_t i=0;i<list.size();++i){assert(list[i].normalized_path==expected[i]);vector<unsigned char> bytes;assert(reader.Read(path,list[i],&bytes,8*1024*1024));assert(bytes==readFile(dir+expected[i]));
  CbzDecodedPage result;assert(DecodeCbzPageImageWithContext(bytes,2,400,240,&result,&ctx,nullptr,false));assert(result.original_width==700&&result.original_height==900);
  assert(result.source_bitmap.width>0&&result.source_bitmap.height>0&&result.source_bitmap.pixels.size()==(size_t)result.source_bitmap.width*result.source_bitmap.height);
  if(expected[i].find(".webp")!=string::npos||expected[i].find(".WEBP")!=string::npos||expected[i].find(".WeBP")!=string::npos){CbzDecodedPage direct;assert(DecodeCbzPageImageWithContext(readFile(dir+expected[i]),2,400,240,&direct,&ctx,nullptr,false));assert(result.source_bitmap.pixels==direct.source_bitmap.pixels);}
  fprintf(log," page=%s bitmap=%dx%d first_pixel=%04x\n",expected[i].c_str(),result.source_bitmap.width,result.source_bitmap.height,result.source_bitmap.pixels[0]);fflush(log);
 }
 // Close and re-index the archive; an exact numeric resume position still
 // addresses the same entry. App persistence is validated separately.
 if(!expected.empty()){size_t resume=expected.size()-1;reader.Close();vector<CbzPageEntry> reopened;assert(reader.Index(path,&reopened)&&reopened.size()==list.size());assert(reopened[resume].normalized_path==expected[resume]);vector<unsigned char> b;assert(reader.Read(path,reopened[resume],&b,8*1024*1024));assert(b==readFile(dir+expected[resume]));fprintf(log," reopen_idx=%zu exact=%s\n",resume,expected[resume].c_str());}
 ResetCbzDecodeContext(&ctx);
}
struct FakeBook {
 vector<CbzPageEntry> entries;string file="mixed.cbz";int pos=-1;bool online=false;
 const char* GetFileName()const{return file.c_str();} int GetPageCount()const{return entries.size();}
 void SetPosition(int p){pos=p;}
 bool HasLocalWebpIndex()const{if(online)return false;for(auto&e:entries)if(HasExtCI(e.normalized_path.c_str(),".webp"))return true;return false;}
 int MapLegacyWebpPage(int p,int c)const{return online?-1:cbz_legacy_progress::MapWebpPage(entries,p,c);}
};
static void resumeLegacy(FILE*log,const string&dir){
 if(!supportsWebp)return;
 CbzArchiveReader reader;FakeBook b;assert(reader.Index(dir+"mixed.cbz",&b.entries)&&b.entries.size()==4);
 m3::Progress12 old{"mixed.cbz",1,2};old.restore(&b);assert(b.pos==2&&old.page==1&&old.count==2);assert(b.entries[b.pos].normalized_path=="0003.PNG");
 auto &guard=m3::legacyWebpResume();m3::Progress12 visible{"mixed.cbz",-1,0};
 visible.shown("mixed.cbz",2,4);assert(!guard.maySave(visible.file,visible.page,visible.count));
 visible.shown("mixed.cbz",2,4);assert(!guard.maySave(visible.file,visible.page,visible.count));
 // A failed/not-ready page, unrelated redraw, or unrequested change does not
 // authorize a migration. Only a valid image at explicit target does.
 visible.shown("mixed.cbz",3,4);assert(!guard.maySave(visible.file,visible.page,visible.count));
 guard.navigated("mixed.cbz",2,3,4);visible.shown("mixed.cbz",3,4,false);assert(!guard.maySave(visible.file,visible.page,visible.count));
 visible.shown("mixed.cbz",3,4,true);assert(guard.maySave(visible.file,visible.page,visible.count));
 // Same archive basename + old count may also be a replacement. A suggested
 // ordinal is allowed but an immediate exit preserves original marker.
 vector<unsigned char> original,replacement;assert(reader.Read(dir+"mixed.cbz",b.entries[2],&original,8*1024*1024));
 assert(reader.Index(dir+"replaced/mixed.cbz",&b.entries));assert(reader.Read(dir+"replaced/mixed.cbz",b.entries[2],&replacement,8*1024*1024));assert(original!=replacement);
 old.restore(&b);assert(b.pos==2);visible.shown("mixed.cbz",2,4);assert(!guard.maySave(visible.file,visible.page,visible.count));assert(old.page==1&&old.count==2);
 // Mismatch without a defensible ordinal is also protected on no-turn exit.
 m3::Progress12 unknown{"mixed.cbz",1,3};b.pos=-1;unknown.restore(&b);assert(b.pos==-1);visible.shown("mixed.cbz",0,4);assert(!guard.maySave(visible.file,visible.page,visible.count));
 assert(reader.Index(dir+"mixed.cbz",&b.entries));
 m3::Progress12 old0{"mixed.cbz",0,2};old0.restore(&b);assert(b.pos==0);
 m3::Progress12 modern{"mixed.cbz",1,4};modern.restore(&b);assert(b.pos==1&&guard.maySave("mixed.cbz",1,4));
 for(auto invalid:{m3::Progress12{"different.cbz",1,2},m3::Progress12{"mixed.cbz",2,2},m3::Progress12{"mixed.cbz",0,3},m3::Progress12{"mixed.cbz",-1,2}}){b.pos=-1;invalid.restore(&b);assert(b.pos==-1);}
 b.online=true;old.restore(&b);assert(b.pos==-1);b.online=false;
 m3::passage15().entry=-1;old.restore(&b);assert(b.pos==3);m3::passage15().entry=0;
 assert(reader.Index(dir+"legacy.cbz",&b.entries));b.file="legacy.cbz";m3::Progress12 same{"legacy.cbz",1,2};same.restore(&b);assert(b.pos==1);
 assert(reader.Index(dir+"only-webp.cbz",&b.entries));b.file="only-webp.cbz";m3::Progress12 webp{"only-webp.cbz",2,3};webp.restore(&b);assert(b.pos==2);
 b.entries[0].normalized_path="unexpected.bmp";assert(cbz_legacy_progress::MapWebpPage(b.entries,0,1)<0);
 fprintf(log,"legacy suggested idx1/count2 -> idx2/count4, same-name replacement and unmatched count guard preserved; no-turn/invalid/unrequested save blocked, explicit valid turn allowed; modern and WebP-only exact\n");
}

static void run(FILE*log,const string&dir){
 // Actual WebP decoder test on original synthetic input succeeds even before
 // extension fix: the omission is in the index, not the decoder.
 {auto bytes=readFile(dir+"0002.WeBP");CbzDecodedPage page;
#if defined(M3_COVER_CODECS)
 assert(DecodeCbzPageImage(bytes,2,400,240,&page));assert(page.original_width==700&&page.original_height==900&&!page.source_bitmap.pixels.empty());fprintf(log,"direct_webp=%dx%d\n",page.source_bitmap.width,page.source_bitmap.height);
#else
 assert(!DecodeCbzPageImage(bytes,2,400,240,&page));assert(GetLastCbzDecodeError()[0]);
#endif
 }
 chapter(log,dir,"mixed.cbz",supportsWebp?vector<string>{"0001.jpg","0002.WeBP","0003.PNG","0004.webp"}:vector<string>{"0001.jpg","0003.PNG"});
 chapter(log,dir,"only-webp.cbz",supportsWebp?vector<string>{"0002.WeBP","0004.webp","0010.WEBP"}:vector<string>{});
 chapter(log,dir,"legacy.cbz",{"0001.jpg","0003.PNG"});
 {CbzArchiveReader reader;vector<CbzPageEntry> list;const string path=dir+"invalid.cbz";const bool ok=reader.Index(path,&list);assert(ok==supportsWebp);if(ok){assert(list.size()==1);vector<unsigned char> body;assert(reader.Read(path,list[0],&body,8*1024*1024));CbzDecodedPage page;assert(!DecodeCbzPageImage(body,2,400,240,&page));assert(page.source_bitmap.pixels.empty()&&GetLastCbzDecodeError()[0]);fprintf(log,"invalid payload rejected: %s\n",GetLastCbzDecodeError());}}
 resumeLegacy(log,dir);
 fprintf(log,"DONE exact order, byte read, decode, reopen, invalid=%d\n",supportsWebp);fflush(log);
}
#ifdef __3DS__
int main(){gfxInitDefault();consoleInit(GFX_TOP,nullptr);FILE*log=fopen("sdmc:/webp-cbz-qa.txt","w");if(!log)return 1;run(log,"sdmc:/webp-qa/");fclose(log);puts("DONE");while(aptMainLoop()){hidScanInput();if(hidKeysDown()&KEY_START)break;gfxFlushBuffers();gfxSwapBuffers();gspWaitForVBlank();}gfxExit();return 0;}
#else
int main(int argc,char**argv){assert(argc==2);run(stdout,string(argv[1])+"/");}
#endif

#include "menus/cbz_chapter_menu_budget.h"
#include <string>
#include <vector>
#include <cassert>
#include <cstdio>
using u16=uint16_t;using u8=uint8_t;
struct ChapterEntry{u16 page;u8 level;std::string title;};
enum TocQuality{TOC_QUALITY_UNKNOWN,TOC_QUALITY_STRONG,TOC_QUALITY_MIXED};
struct Book{bool cbz=true;TocQuality q=TOC_QUALITY_STRONG;int format=0;std::vector<ChapterEntry> chapters;bool IsCbz()const{return cbz;}TocQuality GetTocQuality()const{return q;}const std::vector<ChapterEntry>&GetChapters()const{return chapters;}size_t GetPageCount()const{return 8192;}};
struct Text{};struct Button{char row[224];};
namespace m3{namespace readercopy{static const char*Current(bool,const char*s){return s;}}}
static const char*TocQualityLabel(TocQuality){return "index";}
#define DBG_LOGF_CAT(...) ((void)0)
#define DBG_LOGF(...) ((void)0)
struct ChapterMenu{
 bool approx_pending_=false;std::string header;
 std::vector<std::string>entry_titles;std::vector<u16>entry_pages;std::vector<u8>entry_levels;std::vector<int>approx_page_cache;
 void SetHeaderTitle(const std::string&s){header=s;}
 void BuildEntries(Book*,Text*,std::vector<std::string>&,std::vector<u16>&);
};
#include "under-test.inc"
int main(){
 Book book;Text text;ChapterMenu menu;
 for(int i=0;i<4096;i++)book.chapters.push_back(ChapterEntry{(u16)(i*2),0,std::string(512,'a'+i%26)});
 std::vector<std::string>labels;std::vector<u16>pages;
 auto&budget=network_buffer_guard::TestAvailableBytes();size_t charge=0;assert(cbz_chapter_menu_budget::Estimate(book.chapters,sizeof(Button),charge));
 budget.store(network_buffer_guard::kSpareHeapBytes+1048576);
 menu.BuildEntries(&book,&text,labels,pages);
 assert(labels.empty()&&pages.empty()&&menu.entry_pages.empty()&&menu.entry_titles.empty()&&menu.header=="Not enough memory");
 budget.store(UINT64_MAX);menu.BuildEntries(&book,&text,labels,pages);
 assert(labels.size()==4096&&pages.size()==4096&&menu.entry_pages.size()==4096&&menu.entry_levels.size()==4096&&menu.entry_titles.empty()&&menu.approx_page_cache.empty()&&menu.header=="index");
 for(size_t i=0;i<labels.size();i++)assert(labels[i]==book.chapters[i].title&&pages[i]==book.chapters[i].page&&menu.entry_pages[i]==pages[i]&&!menu.entry_levels[i]);
 labels.clear();pages.clear();book.cbz=false;book.q=TOC_QUALITY_MIXED;book.chapters.resize(2);book.chapters[1].level=1;
 budget.store(network_buffer_guard::kSpareHeapBytes);menu.BuildEntries(&book,&text,labels,pages);
 assert(labels.size()==2&&labels[1]=="- "+book.chapters[1].title&&menu.entry_titles[1]==book.chapters[1].title&&menu.entry_levels[1]==1&&menu.approx_page_cache.size()==2);
 budget.store(UINT64_MAX);
 printf("PASS optional CBZ chapter menu guard, 4096 exact titles/targets, legacy approximate path unchanged; estimated bytes=%zu\n",charge);
}

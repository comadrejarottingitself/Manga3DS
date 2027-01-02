#include <cassert>
#include <cstdint>
#include <string>
#include <vector>
#include <cstdio>
using u16=uint16_t;using u8=uint8_t;
struct Button {static int live;std::string title;Button():title(512,'x'){++live;}~Button(){--live;}};int Button::live=0;
struct Book{bool cbz=true;bool IsCbz()const{return cbz;}};
struct PagedListMenu{
 std::vector<Button*>buttons;std::vector<u16>target_pages,page_sizes;u16 selected=42,page=10,pagesize=4;bool dirty=true;
 void ReleaseRows();
 ~PagedListMenu(){for(auto*p:buttons)delete p;}
};
struct ChapterMenu:PagedListMenu{
 Book*current_book_=nullptr;std::vector<std::string>entry_titles;std::vector<u16>entry_pages;std::vector<u8>entry_levels;std::vector<int>approx_page_cache;std::string approx_query_;bool approx_pending_=true;
 void ReleaseBeforeLeave();
};
#include "release-rows.inc"
#include "release-chapter.inc"
int main(){
 Book book;ChapterMenu menu;menu.current_book_=&book;
 for(int k=0;k<4;k++){
  for(int i=0;i<4096;i++){menu.buttons.push_back(new Button);menu.target_pages.push_back(i);menu.page_sizes.push_back(1);menu.entry_titles.push_back(std::string(512,'y'));menu.entry_pages.push_back(i);menu.entry_levels.push_back(i%4);menu.approx_page_cache.push_back(-1);}menu.approx_query_=std::string(1000,'z');menu.approx_pending_=true;
  book.cbz=false;menu.ReleaseBeforeLeave();assert(Button::live==4096&&menu.buttons.size()==4096&&menu.entry_titles.size()==4096&&menu.approx_pending_);
  book.cbz=true;menu.ReleaseBeforeLeave();assert(Button::live==0&&menu.buttons.capacity()==0&&menu.target_pages.capacity()==0&&menu.page_sizes.capacity()==0&&menu.entry_titles.capacity()==0&&menu.entry_pages.capacity()==0&&menu.entry_levels.capacity()==0&&menu.approx_page_cache.capacity()==0&&menu.approx_query_.empty()&&!menu.approx_pending_&&!menu.dirty&&menu.selected==0&&menu.page==0&&menu.pagesize==7);
  menu.ReleaseBeforeLeave();assert(Button::live==0);
 }
 puts("PASS CBZ chapter row release: 4 cycles x4096, all rows/capacities cleared, legacy unchanged");
}

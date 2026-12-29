// Actual StatsController::Draw and BookInfo drawing tail. Time, selected book,
// and pre-wrapped metadata are fixture inputs, no live user data.
static uint32_t WallNow(){return 1798135200u;}
struct StatsController {
  FixtureApp app_;reading_stats::Store store_;Button back_button_,finished_button_;
  StatsController():back_button_(app_.ts.get()),finished_button_(app_.ts.get()){
    back_button_.SetStyle(BUTTON_STYLE_SETTING);back_button_.Move(5,282);back_button_.Resize(230,30);back_button_.Label("back to settings");
    finished_button_.SetStyle(BUTTON_STYLE_SETTING);finished_button_.Move(5,246);finished_button_.Resize(230,30);
  }
  Book*ShownBook(){return app_.GetCurrentBook();}bool BuildKey(Book*,std::string*)const;void Draw();
};
#include "stats-draw-under-test.inc"
struct BookInfoFixture {
  std::unique_ptr<Text> ts{new Text};Book data;struct {u8 book_info_page=0;bool book_info_dirty=true;}nav_;
  Button buttonprev{ts.get()},buttonback{ts.get()},buttonnext{ts.get()};
  BookInfoFixture(){buttonprev.Move(screen_layout::kFooterLeftX,screen_layout::kFooterY);buttonprev.Resize(screen_layout::kFooterNavW,screen_layout::kFooterButtonH);buttonprev.Label("prev");buttonprev.SetIcon(UI_BUTTON_ICON_PREV);
    buttonback.Move(screen_layout::kFooterMidX,screen_layout::kFooterY);buttonback.Resize(screen_layout::kFooterMidW,screen_layout::kFooterButtonH);buttonback.Label("back");buttonback.SetIcon(UI_BUTTON_ICON_BACK);
    buttonnext.Move(screen_layout::kFooterRightX,screen_layout::kFooterY);buttonnext.Resize(screen_layout::kFooterNavW,screen_layout::kFooterButtonH);buttonnext.Label("next");buttonnext.SetIcon(UI_BUTTON_ICON_NEXT);}
  void Draw(){
#include "bookinfo-geometry-under-test.inc"
    Book*book=&data;
    auto loc=[&](const char*key){return m3::readercopy::Current(book->IsCbz(),key);};
    struct InfoItem{const char*label;std::vector<std::string> lines;};
    std::vector<InfoItem> info_groups[2]={{{"title",{"Example manga"}},{"author",{"Example author"}},{"series",{"Example series"}},{"language",{"English"}},{"format",{"CBZ"}},{"page",{"64"}},{"pages",{"127"}},{"chapters",{"8"}},{"last read",{"2026-12-24"}}},{{"status",{"50% read"}},{"time read",{"1h 12m"}},{"sessions",{"3"}},{"pages read",{"64"}},{"publisher",{"Example publisher"}},{"published",{"2026"}},{"subjects",{"Drama"}}}};
    for(auto &group:info_groups)for(auto &item:group)item.label=loc(item.label);
    const int info_page_lines=std::max(1,(footer_y-body_start_y)/row_h);
    std::vector<int> info_starts[2];for(int g=0;g<2;g++){std::vector<int> heights;for(const auto&i:info_groups[g])heights.push_back(i.lines.size());text_wrap_utils::PageStarts(heights.data(),(int)heights.size(),info_page_lines,0,&info_starts[g]);}
    struct StyledRenderLine{std::string text;int style;};
    std::vector<StyledRenderLine> wrapped_desc_lines={{"A short synopsis for this fixture.",TEXT_STYLE_BROWSER},{"The actual library description is",TEXT_STYLE_BROWSER},{"not available in this host render.",TEXT_STYLE_BROWSER}};
    const int info_pages[2]={(int)info_starts[0].size(),(int)info_starts[1].size()};
    const int kBookInfoPageCount=info_pages[0]+info_pages[1]+1;
#include "bookinfo-draw-under-test.inc"
  }
};
static void captureBookInfoStats(const std::string&out){
  StatsController stats;
  auto &s=stats.store_;uint32_t today=reading_stats::DayOf(WallNow());s.AddSeconds(today,3600);s.AddSeconds(today-1,2400);s.AddSeconds(today-2,1800);s.AddPages(98);s.AddSession();s.AddSession();
  auto b=s.GetOrCreate(reading_stats::Store::KeyFor("fixture","Example.cbz"));b->total_seconds=3600;b->sessions=2;b->pages_read=64;b->progress_permille=500;b->last_read=WallNow();
  stats.Draw();auto &t=*stats.app_.ts;assert(!t.text_color_override);save(t,out+"/legacy-stats-top.ppm",true);save(t,out+"/legacy-stats-bottom.ppm");
  for(auto lang:m3::locale::AvailableUiLanguages()){m3::fixture_lang=lang;BookInfoFixture bi;for(int page=0;page<3;page++){bi.nav_.book_info_page=(u8)page;bi.Draw();save(*bi.ts,out+"/legacy-bookinfo-"+m3::locale::Code(lang)+"-page"+std::to_string(page+1)+".ppm");}}
  puts("PASS: extracted StatsController::Draw and App::RunBookInfoFrame drawing tail with native logical RGB565 buffers; fixture data, canaries intact");
}

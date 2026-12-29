// Fixture models contain only state/data members needed by extracted draws;
// real draw and geometry helper implementations are included verbatim.
struct Menu { virtual u16 GetPageCount() const { return 1; } };
struct PagedListMenu : Menu {
  Text *ts;Book cbz;Book *current_book_=nullptr;std::string header_title;std::vector<Button*> buttons;std::vector<u16> page_sizes;
  Button prev,prefs,next;Button *buttonprev=&prev,*buttonprefs=&prefs,*buttonnext=&next;
  u16 page=0,selected=1,pagesize=7;bool dirty=true;
  PagedListMenu(Text&t,const std::string&title):ts(&t),header_title(title),prev(&t),prefs(&t),next(&t){}
  ~PagedListMenu(){for(auto b:buttons)delete b;}
  void LayoutFooterButtons();void Draw();
  u16 GetPageStart(u16)const;u16 GetPageSize(u16)const;u16 GetCurrentPage()const;u16 GetPageCount()const override;
};
#include "paged-list-under-test.inc"
struct FontMenu {
  enum View { VIEW_TARGETS, VIEW_FILES };View viewState=VIEW_TARGETS;
  Text *ts;std::vector<Button*> buttons,targetButtons;std::vector<int> filePageSizes,targetPageSizes;
  Button prev,prefs,next;Button *buttonprev=&prev,*buttonprefs=&prefs,*buttonnext=&next;
  u8 targetSelected=font_config_utils::FONT_TARGET_REGULAR,targetPage=0;
  u16 page=0,selected=1;bool dirty=true;
  FontMenu(Text&t):ts(&t),prev(&t),prefs(&t),next(&t){
    // Production shares App::buttonprev/next already initialized by
    // LayoutBrowserNavButtons. Match the first entry from that view.
    prev.Move(screen_layout::kFooterLeftX,screen_layout::kFooterY);prev.Resize(screen_layout::kFooterNavW,screen_layout::kFooterButtonH);prev.Label("prev");
    next.Move(screen_layout::kFooterRightX,screen_layout::kFooterY);next.Resize(screen_layout::kFooterNavW,screen_layout::kFooterButtonH);next.Label("next");
  }
  ~FontMenu(){for(auto b:buttons)delete b;for(auto b:targetButtons)delete b;}
  void draw();u16 GetPageCount()const;u16 GetCurrentPage()const;
  u8 getTargetPageCount()const;u8 getTargetCurrentPage()const;u8 getTargetPageStart()const;u8 getTargetPageEnd()const;
};
#include "font-draw-under-test.inc"
struct GoToPageDialog {
  FixtureApp &app_;bool open_=true;int target_page_=0;
  explicit GoToPageDialog(FixtureApp&a):app_(a){}void Draw();
};
#include "slider-draw-under-test.inc"
static Button* makeEntry(Text&t,const char*name,const char*detail=nullptr){
  Button*b=new Button(&t);b->SetLabel1(name);if(detail)b->SetLabel2(detail);b->SetWrap(true);return b;
}
static void rowsForList(PagedListMenu&m,const std::vector<std::pair<std::string,std::string>>&rows){
  std::vector<int> heights,ys,sizes;
  for(const auto&r:rows){
    Button*b=makeEntry(*m.ts,r.first.c_str(),r.second.empty()?nullptr:r.second.c_str());
    m.buttons.push_back(b);b->Resize(LIST_ROW_W,LIST_ROW_H);
    int count=b->WrappedLineCount(LIST_ROW_W);
    int h=button_text_layout::HeightForLines(count,m.ts->GetHeight(),m.ts->GetAscent(),m.ts->GetDescent(),LIST_ROW_H);
    h=std::min(h,LIST_ROWS_BOTTOM-LIST_ROW_Y0);b->Resize(LIST_ROW_W,h);heights.push_back(h);
  }
  text_wrap_utils::LayoutRows(heights.data(),(int)heights.size(),LIST_ROW_Y0,LIST_ROWS_BOTTOM,LIST_ROW_GAP,&sizes,&ys);
  for(auto n:sizes)m.page_sizes.push_back((u16)n);
  for(size_t i=0;i<ys.size();i++)m.buttons[i]->Move(LIST_ROW_X,(u16)ys[i]);
}
static void captureList(const std::string&out){
  Text t;
  {
    PagedListMenu m(t,"index");rowsForList(m,{{"Chapter 01","page 1"},{"Chapter 02","page 19"},{"Chapter 03","page 42"},{"Chapter 04","page 57"},{"Chapter 05","page 78"},{"Chapter 06","page 95"},{"Chapter 07","page 119"},{"Afterword","page 126"}});
    m.Draw();assert(!m.dirty&&!t.text_color_override);save(t,out+"/legacy-index-page1.ppm");
    m.page=1;m.selected=m.GetPageStart(m.page);m.dirty=true;m.Draw();assert(!m.dirty);save(t,out+"/legacy-index-page2.ppm");
  }
  for(auto lang:m3::locale::AvailableUiLanguages()){
    m3::fixture_lang=lang;t.Reset();PagedListMenu m(t,m3::readercopy::Current(true,"index (approx)"));m.current_book_=&m.cbz;
    rowsForList(m,{{"Chapter 01","page 1"},{"Chapter 02","page 19"},{"Chapter 03","page 42"}});
    m.Draw();assert(!m.dirty);save(t,out+"/legacy-index-"+m3::locale::Code(lang)+".ppm");
  }
  t.Reset();{
    PagedListMenu m(t,"bookmarks");rowsForList(m,{{"Bookmark 01","page 13"},{"Bookmark 02","page 38"},{"Bookmark 03","page 73"},{"Bookmark 04","page 110"}});m.Draw();assert(!m.dirty);save(t,out+"/legacy-bookmarks-fixture.ppm");
  }
}
static void captureFont(const std::string&out){
  Text t;FontMenu m(t);
  for(unsigned i=0;i<font_config_utils::FONT_TARGET_COUNT;i++)m.targetButtons.push_back(makeEntry(t,font_config_utils::GetFontTargetLabel(i),"LiberationSans-Regular.ttf"));
  const char* names[]={"DroidSansFallbackFull.ttf","LiberationMono-Bold.ttf","LiberationMono-BoldItalic.ttf","LiberationMono-Italic.ttf","LiberationMono-Regular.ttf","LiberationSans-Bold.ttf","LiberationSans-BoldItalic.ttf","LiberationSans-Italic.ttf","LiberationSans-Regular.ttf","LiberationSerif-Regular.ttf"};
  for(auto s:names)m.buttons.push_back(makeEntry(t,s));
  LayoutButtonPages(&t,m.targetButtons,&m.targetPageSizes);LayoutButtonPages(&t,m.buttons,&m.filePageSizes);
  m.targetSelected=font_config_utils::FONT_TARGET_BROWSER;m.draw();assert(!m.dirty&&!t.text_color_override);save(t,out+"/legacy-font-targets-page1.ppm");
  m.targetPage=1;m.targetSelected=m.getTargetPageStart();m.dirty=true;m.draw();save(t,out+"/legacy-font-targets-page2.ppm");
  m.viewState=FontMenu::VIEW_FILES;m.page=0;m.targetSelected=font_config_utils::FONT_TARGET_BROWSER;m.selected=2;m.draw();save(t,out+"/legacy-font-files-page1.ppm");
  m.page=1;m.selected=(u16)PageStartOf(m.filePageSizes,1);m.draw();save(t,out+"/legacy-font-files-page2.ppm");
}
static void captureSlider(const std::string&out){
  FixtureApp a;GoToPageDialog d(a);Text *t=a.ts.get();t->SetScreen(t->screenright);
  // The actual overlay is drawn on a representative native settings background.
  const char*states[]={"first","middle","last"};int pages[]={0,63,126};
  for(auto lang:m3::locale::AvailableUiLanguages())for(int n=0;n<3;n++){
    m3::fixture_lang=lang;
    t->Reset();t->ClearScreen();nocturne_legacy::field(t);button(*t,5,0,230,36,m3::readercopy::Current(true,"go to page"),true);button(*t,5,38,230,36,m3::readercopy::Current(true,"reading mode"),false,m3::locale::TranslateCStr(lang,"Normal"));
    d.target_page_=pages[n];d.Draw();assert(!t->text_color_override);save(*t,out+"/legacy-slider-"+m3::locale::Code(lang)+"-"+states[n]+".ppm");
  }
}
static void renderExtra(const std::string&out){captureList(out);captureFont(out);captureSlider(out);puts("PASS: extracted PagedListMenu::Draw, FontMenu::draw, GoToPageDialog::Draw; fixture data and real geometry; RGB565 canaries intact");}

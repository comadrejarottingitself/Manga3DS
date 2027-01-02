#pragma once
#include <vector>
#include <algorithm>
namespace home_shelf_layout {
// Keep the familiar single row at up to six shelves. Larger libraries use a
// five-shelf window centred on selection instead of squeezing every label into
// a few pixels. Zero width means off-screen, not an untouchable ghost tab.
inline std::vector<int> Fit(const std::vector<int>& natural,int selected){
 const int n=(int)natural.size();if(!n)return {};
 selected=std::max(0,std::min(n-1,selected));
 const int visible=n>6?5:n;
 const int first=n>6?std::max(0,std::min(n-visible,selected-visible/2)):0;
 const int budget=300,minimum=std::min(36,budget/visible);
 std::vector<int>w(n,0);for(int i=first;i<first+visible;i++)w[i]=minimum;
 int remaining=budget-minimum*visible;
 const int add=std::min(remaining,std::max(0,natural[selected]-minimum));w[selected]+=add;remaining-=add;
 while(remaining>0){bool moved=false;for(int i=first;i<first+visible&&remaining>0;i++)if(i!=selected&&w[i]<std::max(minimum,natural[i])){++w[i];--remaining;moved=true;}if(!moved)break;}
 return w;
}
inline int FirstVisible(const std::vector<int>&w){for(size_t i=0;i<w.size();++i)if(w[i]>0)return (int)i;return -1;}
inline int LastVisible(const std::vector<int>&w){for(size_t i=w.size();i>0;i--)if(w[i-1]>0)return (int)i-1;return -1;}
inline int Hit(const std::vector<int>&w,int x){
 const int first=FirstVisible(w),last=LastVisible(w);
 if(x>=0&&x<10&&first>0)return first-1;
 if(x>=310&&x<320&&last>=0&&last+1<(int)w.size())return last+1;
 int start=10;for(size_t i=0;i<w.size();++i){if(w[i]>0&&x>=start&&x<start+w[i])return (int)i;start+=w[i];}return -1;
}
}

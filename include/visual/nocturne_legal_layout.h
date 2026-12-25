#pragma once
#include <string>
#include <vector>
#include <cstddef>
#include <algorithm>
namespace nocturne_legal {
// Visual wrapping only; license bytes remain intact in packaged files.
// Split strictly at UTF-8 code point boundaries and preserve empty lines.
inline size_t next(const std::string &s,size_t pos) {
 if(pos>=s.size())return s.size();
 unsigned char x=(unsigned char)s[pos];size_t n=x<0x80?1:x>=0xc2&&x<=0xdf?2:x>=0xe0&&x<=0xef?3:x>=0xf0&&x<=0xf4?4:1;
 if(pos+n>s.size())return pos+1;
 for(size_t i=1;i<n;++i)if(((unsigned char)s[pos+i]&0xc0)!=0x80)return pos+1;
 return pos+n;
}
template<class Advance> inline std::vector<std::string> wrap(const std::string&s,int width,Advance advance) {
 std::vector<std::string> lines;
 for(size_t pos=0;pos<s.size();) {
  if(s[pos]=='\r'){++pos;continue;}
  if(s[pos]=='\n'){lines.emplace_back();++pos;continue;}
  size_t end=pos,space=pos;int used=0;
  while(end<s.size()&&s[end]!='\r'&&s[end]!='\n'){
   size_t n=next(s,end);int a=std::max(0,advance(s,end,n));
   if(used+a>width&&end>pos)break;
   used+=a;if(s[end]==' ')space=n;end=n;
   if(used>width)break;
  }
  if(end==pos){end=next(s,pos);}
  size_t breakAt=end;
  if(end<s.size()&&s[end]!='\n'&&s[end]!='\r'&&space>pos)breakAt=space;
  lines.emplace_back(s.substr(pos,breakAt-pos));pos=breakAt;
  if(pos<s.size()&&s[pos]=='\r')++pos;
  if(pos<s.size()&&s[pos]=='\n')++pos;
 }
 if(lines.empty())lines.emplace_back();return lines;
}
constexpr int TopLines=12,BottomLines=10,PageLines=TopLines+BottomLines;
inline int pageCount(size_t lines){return std::max(1,int((lines+PageLines-1)/PageLines));}
inline int stepPage(int p,int delta,int count){return std::max(0,std::min(count-1,p+delta));}
}

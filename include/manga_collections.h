#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <set>
#include "manga_work_preferences.h"
namespace m3 { namespace collections {
using std::string;struct Collection{unsigned id;string name;std::vector<string> refs;Collection(unsigned i=0,const string&n=string()):id(i),name(n){} Collection(unsigned i,string&&n):id(i),name(std::move(n)){} };struct Store{std::vector<Collection> lists;};constexpr size_t MaxLists=12,MaxRefs=512,MaxBytes=300000;
inline bool ValidName(const string&s){return !s.empty()&&s.size()<=64&&s.find_first_of("\t\r\n") == string::npos;}
inline int Find(const Store&s,unsigned id){for(size_t i=0;i<s.lists.size();i++)if(s.lists[i].id==id)return (int)i;return -1;}
inline bool Unique(const Store&s,const string&name,unsigned except=0){for(const auto&l:s.lists)if(l.id!=except&&l.name==name)return false;return true;}
inline size_t Count(const Store&s){size_t n=0;for(auto&l:s.lists)n+=l.refs.size();return n;}
inline size_t SerializedSize(const Store&s){size_t bytes=9;for(const auto&l:s.lists){const size_t row=4+workprefs::Digits(l.id);bytes+=row+l.name.size();for(const auto&r:l.refs)bytes+=row+r.size();}return bytes;}
inline string Serialize(const Store&s){string t;t.reserve(SerializedSize(s));t="M3COLL\t1\n";for(const auto&l:s.lists){const string id=std::to_string(l.id);t+="L\t";t+=id;t+='\t';t+=l.name;t+='\n';for(const auto&r:l.refs){t+="R\t";t+=id;t+='\t';t+=r;t+='\n';}}return t;}
inline bool Parse(const string&t,Store&out){if(t.size()>MaxBytes||t.compare(0,9,"M3COLL\t1\n"))return false;Store s;size_t p=9,n=0;while(p<t.size()){size_t e=t.find('\n',p),a=t.find('\t',p),b=a==string::npos?a:t.find('\t',a+1);if(e==string::npos||a!=p+1||b>=e||b-a-1>20||e-b-1>512)return false;uint64_t id;if(!workprefs::NumberSlice(t,a+1,b,id)||id==0||id>UINT_MAX)return false;string v=t.substr(b+1,e-b-1);int i=Find(s,(unsigned)id);if(t[p]=='L'){if(i>=0||s.lists.size()>=MaxLists||!ValidName(v)||!Unique(s,v))return false;s.lists.emplace_back((unsigned)id,std::move(v));}else if(t[p]=='R'){if(i<0||!workprefs::ValidRef(v)||n>=MaxRefs)return false;auto&r=s.lists[i].refs;if(std::find(r.begin(),r.end(),v)!=r.end())return false;r.push_back(std::move(v));++n;}else return false;p=e+1;}out=std::move(s);return true;}
inline bool Create(Store&s,const string&name,unsigned&id){if(!ValidName(name)||!Unique(s,name)||s.lists.size()>=MaxLists)return false;id=1;while(Find(s,id)>=0)++id;s.lists.emplace_back(id,name);return true;}
inline bool Rename(Store&s,unsigned id,const string&name){int i=Find(s,id);if(i<0||!ValidName(name)||!Unique(s,name,id))return false;s.lists[i].name=name;return true;}
inline bool Remove(Store&s,unsigned id){int i=Find(s,id);if(i<0)return false;s.lists.erase(s.lists.begin()+i);return true;}
inline bool Toggle(Store&s,unsigned id,const string&ref){int i=Find(s,id);if(i<0||!workprefs::ValidRef(ref))return false;auto&r=s.lists[i].refs;auto it=std::find(r.begin(),r.end(),ref);if(it!=r.end()){r.erase(it);return true;}if(Count(s)>=MaxRefs)return false;r.push_back(ref);return true;}
} }

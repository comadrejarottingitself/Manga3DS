#pragma once
#include <string>
#include <map>
#include <vector>
#include <cstdint>
#include <climits>
#include <algorithm>
namespace m3 { namespace workprefs {
using std::string;enum class Field{Status=0,Mode=1,Zoom=2,Direction=3};struct Value{int value;uint64_t seq;string ref;Value(int v=-1,uint64_t q=0,const string&r=string()):value(v),seq(q),ref(r){} Value(int v,uint64_t q,string&&r):value(v),seq(q),ref(std::move(r)){} };using Key=std::pair<string,Field>;struct Store{std::map<Key,Value> values;uint64_t seq=0;};constexpr size_t MaxRecords=2048,MaxBytes=512*1024;
inline bool ValidRef(const string&s){return s.size()>8&&s.size()<=512&&s.compare(0,8,"https://")==0&&s.find_first_of("\t\r\n ")==string::npos;}
inline bool Valid(Field f,int v){if(v==-1)return true;switch(f){case Field::Status:return v>=0&&v<=2;case Field::Mode:return v>=0&&v<=3;case Field::Zoom:return v>=2&&v<=6;case Field::Direction:return v==0||v==1;}return false;}
inline bool Number(const string&s,uint64_t&v){if(s.empty()||s.size()>20)return false;v=0;for(char c:s){if(c<'0'||c>'9'||v>(UINT64_MAX-(c-'0'))/10)return false;v=v*10+(c-'0');}return true;}
inline size_t Digits(uint64_t n){size_t d=1;while(n>=10){n/=10;++d;}return d;}
inline size_t SignedDigits(int n){return n<0?1+Digits((uint64_t)-(int64_t)n):Digits((uint64_t)n);}
inline size_t SerializedSize(const Store&s){size_t bytes=9;for(const auto&kv:s.values){bytes+=kv.first.first.size()+kv.second.ref.size()+5+SignedDigits((int)kv.first.second)+SignedDigits(kv.second.value)+Digits(kv.second.seq);}return bytes;}
inline string Serialize(const Store&s){string out;out.reserve(SerializedSize(s));out="M3WORK\t2\n";for(const auto&kv:s.values){out+=kv.first.first;out+='\t';out+=std::to_string((int)kv.first.second);out+='\t';out+=std::to_string(kv.second.value);out+='\t';out+=std::to_string(kv.second.seq);out+='\t';out+=kv.second.ref;out+='\n';}return out;}
// Parse the bounded SD row directly. Only the two retained URL strings
// are materialized, not a transient vector of five copied fields.
inline bool NumberSlice(const string&t,size_t a,size_t b,uint64_t&v){if(b<=a||b-a>20||b>t.size())return false;v=0;for(size_t i=a;i<b;++i){const char c=t[i];if(c<'0'||c>'9'||v>(UINT64_MAX-(c-'0'))/10)return false;v=v*10+(c-'0');}return true;}
inline bool ValidRefSlice(const string&t,size_t a,size_t b){if(b<=a||b-a<=8||b-a>512||b>t.size()||t.compare(a,8,"https://")!=0)return false;const size_t bad=t.find_first_of("\t\r\n ",a);return bad==string::npos||bad>=b;}
inline bool Parse(const string&t,Store&out){
 if(t.size()>MaxBytes||t.compare(0,9,"M3WORK\t2\n")!=0)return false;
 Store s;size_t p=9;
 while(p<t.size()){
  const size_t e=t.find('\n',p);if(e==string::npos||e-p>1088||s.values.size()>=MaxRecords)return false;
  size_t cuts[5]={p,0,0,0,0};size_t at=p;
  for(int f=1;f<5;++f){size_t j=t.find('\t',at);if(j>=e)return false;cuts[f]=j+1;at=j+1;}
  uint64_t field,v,seq;
  if(!ValidRefSlice(t,p,cuts[1]-1)||!ValidRefSlice(t,cuts[4],e)||!NumberSlice(t,cuts[1],cuts[2]-1,field)||field>3||!NumberSlice(t,cuts[3],cuts[4]-1,seq)||!seq)return false;
  int n=-1;const size_t valueEnd=cuts[3]-1;
  if(valueEnd-cuts[2]!=2||t.compare(cuts[2],2,"-1")!=0){if(!NumberSlice(t,cuts[2],valueEnd,v)||v>6)return false;n=(int)v;}
  const auto f=(Field)field;if(!Valid(f,n))return false;
  if(!s.values.emplace(Key{t.substr(p,cuts[1]-1-p),f},Value{n,seq,t.substr(cuts[4],e-cuts[4])}).second)return false;
  s.seq=std::max(s.seq,seq);p=e+1;
 }
 out=std::move(s);return true;
}
inline const Value* FindValue(const Store&s,const std::vector<string>&keys,Field f){
 const Value*best=nullptr;Key lookup;lookup.second=f;
 for(const auto&k:keys){lookup.first.assign(k);auto i=s.values.find(lookup);if(i!=s.values.end()&&i->second.seq>(best?best->seq:0))best=&i->second;}
 return best;
}
inline Value Get(const Store&s,const std::vector<string>&keys,Field f){const auto*v=FindValue(s,keys,f);return v?*v:Value{};}
inline int GetNumber(const Store&s,const std::vector<string>&keys,Field f){const auto*v=FindValue(s,keys,f);return v?v->value:-1;}
struct Numbers {int value[4]={-1,-1,-1,-1};uint64_t seq[4]={0,0,0,0};};
inline Numbers GetNumbers(const Store&s,const std::vector<string>&keys){
 Numbers out;Key lookup;lookup.second=Field::Status;
 // A work has at most four adjacent sorted field keys. The borrowed value
 // never copies its URL, and the same newest sequence/tie rule is retained.
 for(const auto&k:keys){lookup.first.assign(k);auto i=s.values.lower_bound(lookup);
  for(;i!=s.values.end()&&i->first.first==k;++i){const int f=(int)i->first.second;if(f>=0&&f<4&&i->second.seq>out.seq[f]){out.seq[f]=i->second.seq;out.value[f]=i->second.value;}}
 }
 return out;
}
inline bool Stage(const Store&s,const std::vector<string>&keys,Field f,int n,const string&ref,Store&out){if(keys.empty()||!ValidRef(keys[0])||!ValidRef(ref)||!Valid(f,n)||s.seq==UINT64_MAX)return false;Store t=s;for(const auto&k:keys)t.values.erase({k,f});t.values[{keys[0],f}]={n,++t.seq,ref};if(t.values.size()>MaxRecords||SerializedSize(t)>MaxBytes)return false;out=std::move(t);return true;}
} }

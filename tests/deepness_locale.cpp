#include "manga_translations.h"
#include <cassert>
#include <set>
#include <string>
#include <iostream>
using namespace m3::locale;
int main() {
 size_t count=0;const auto *rows=Entries(count);
 std::set<std::string> keys;
 const Lang langs[]={Lang::Es,Lang::En,Lang::Ru,Lang::Fr,Lang::PtBr,Lang::It};
 for(size_t n=0;n<count;++n){
   const auto& row=rows[n];
   assert(row.es&&*row.es&&keys.insert(row.es).second);
   for(auto lang:langs){
     const char *expected=TextFor(lang,row);
     assert(expected&&*expected);
     assert(Translate(lang,row.es)==expected);
     assert(std::string(TranslateCStr(lang,row.es))==expected);
   }
 }
 const char* const values[][6]={
  {"Abrir","Open","Открыть","Ouvrir","Abrir","Apri"},
  {"Estado","Status","Статус","État","Estado","Stato"},
  {"Pagina","Page","Страница","Page","Página","Pagina"}
 };
 for(auto& row:values)for(int n=0;n<6;++n)assert(Translate(langs[n],row[0])==row[n]);
 assert(Translate(Lang::Ru,"Pagina 17")=="Страница 17");
 assert(Translate(Lang::Fr,"Unknown work XYZ")=="Unknown work XYZ");
 std::cout<<"PASS "<<count<<" unique keys / "<<count*6<<" exact locale lookups and dynamic labels\n";
}

#include "manga_parse.h"
#include "manga_search_unified.h"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace m3;
int main(){using suni::EmptySearchKey;
 assert(!strcmp(EmptySearchKey(2,0,false),"Sin resultados"));
 assert(!strcmp(EmptySearchKey(2,2,false),"Fallaron todas las fuentes."));
 assert(!strcmp(EmptySearchKey(2,2,true),"Tiempo agotado al buscar."));
 assert(!strcmp(EmptySearchKey(2,1,false),"Sin resultados en fuentes disponibles."));
 assert(!strcmp(EmptySearchKey(0,0,false),"No se pudo iniciar la busqueda."));
 suni::UnifiedSearch q;auto gen=q.Begin(locale::Lang::En,"fictional",10);
 suni::Update u;u.generation=gen;u.provider='K';u.kind=suni::Update::Failed;u.error="HTTP 503";assert(q.Apply(u,20));
 u.provider='P';u.kind=suni::Update::Results;u.items.clear();assert(q.Apply(u,30));u.kind=suni::Update::Done;assert(q.Apply(u,31));
 assert(q.Finished()&&q.Entries().empty()&&q.GetMetrics().providerError.size()==1);
 assert(!strcmp(EmptySearchKey(suni::PlanFor(q.ContentLanguage()).size(),q.GetMetrics().providerError.size(),false),"Sin resultados en fuentes disponibles."));
 std::cout<<"PASS completed empty/partial/total failure distinctions\n";
}

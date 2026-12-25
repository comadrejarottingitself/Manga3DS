// Pruebas puras R08E1 (OpenCode): bases, agrupación, portadas, refs,
// rechazo de falsos positivos y aislamiento lingüístico.
#include "manga_parse.h"
#include "manga_grouping.h"
#include "manga_search_unified.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace m3;
using namespace m3::suni;

static Item item(char p, const std::string &url, const std::string &title,
                 const std::string &cover = "") {
  Item it;
  it.provider = p;
  it.url = url;
  it.title = title;
  it.cover = cover;
  return it;
}

static uint32_t addResults(UnifiedSearch &s, uint32_t gen, char p,
                           const std::vector<Item> &items) {
  Update u;
  u.kind = Update::Results;
  u.provider = p;
  u.generation = gen;
  u.latencyMs = 100;
  u.items = items;
  assert(s.Apply(u, 1000));
  Update d;
  d.kind = Update::Done;
  d.provider = p;
  d.generation = gen;
  d.latencyMs = 100;
  assert(s.Apply(d, 1100));
  return gen;
}

int main() {
  // 1) Bases canónicas de los seis proveedores.
  assert(providerOf(K) == 'K' && base(K) == K);
  assert(providerOf(P) == 'P' && base(P) == P);
  assert(providerOf(L) == 'L' && base(L) == L);
  assert(providerOf(I) == 'I' && base(I) == I);
  assert(providerOf(RSITE) == 'R' && base(RSITE) == RSITE);
  assert(providerOf(MSITE) == 'M' && base(MSITE) == MSITE);

  // Planes por idioma: dos proveedores del idioma, nunca de otro.
  auto en = PlanFor(locale::Lang::En);
  auto es = PlanFor(locale::Lang::Es);
  auto ru = PlanFor(locale::Lang::Ru);
  assert(en.size() == 2 && en[0].provider == 'P' && en[1].provider == 'K');
  assert(es.size() == 2 && es[0].provider == 'L' && es[1].provider == 'I');
  assert(ru.size() == 2 && ru[0].provider == 'R' && ru[1].provider == 'M');

  // 4) Agrupación de obras equivalentes con títulos iguales y slugs distintos.
  {
    UnifiedSearch s;
    uint64_t now = 2000;
    uint32_t gen = s.Begin(locale::Lang::En, "berserk", now);
    const std::string pu = P + "/manga/12345/berserk";
    const std::string ku = K + "/manga/berserk-manga.77";
    assert(grp::SeriesKey(pu) != grp::SeriesKey(ku)); // slugs realmente distintos
    addResults(s, gen, 'P', {item('P', pu, "Berserk", "https://img/p.jpg")});
    assert(s.Entries().size() == 1);
    addResults(s, gen, 'K', {item('K', ku, "Berserk", "https://img/k.jpg")});
    assert(s.Entries().size() == 1);
    const Entry &e = s.Entries()[0];
    assert(e.refs.size() == 2);
    assert(e.refs[0].second == pu && e.refs[1].second == ku);
    assert(e.primaryUrl == pu);
    // 3) La portada se conserva durante la agrupación (la primaria manda).
    assert(e.cover == "https://img/p.jpg");
  }

  // 3) Portada de la referencia secundaria si la primaria no trae portada.
  {
    UnifiedSearch s;
    uint64_t now = 3000;
    uint32_t gen = s.Begin(locale::Lang::Es, "berserk", now);
    const std::string lu = L + "/manga/ab12cd/berserk/";
    const std::string iu = I + "/ver/manga/Espadachin/1234567890abcdef";
    addResults(s, gen, 'L', {item('L', lu, "Berserk")});
    addResults(s, gen, 'I', {item('I', iu, "Berserk", "https://img/i.jpg")});
    assert(s.Entries().size() == 1);
    assert(s.Entries()[0].refs.size() == 2);
    assert(s.Entries()[0].cover == "https://img/i.jpg");
  }

  // 7) Rechazo de agrupaciones entre obras diferentes.
  {
    UnifiedSearch s;
    uint64_t now = 4000;
    uint32_t gen = s.Begin(locale::Lang::En, "x", now);
    addResults(s, gen, 'P', {item('P', P + "/manga/1/berserk", "Berserk")});
    addResults(s, gen, 'K',
               {item('K', K + "/manga/berserk-of-gluttony.1", "Berserk of Gluttony")});
    assert(s.Entries().size() == 2);
    for (const auto &e : s.Entries()) assert(e.refs.size() == 1);
  }
  {
    UnifiedSearch s;
    uint64_t now = 5000;
    uint32_t gen = s.Begin(locale::Lang::En, "x", now);
    addResults(s, gen, 'P', {item('P', P + "/manga/1/berserk", "Berserk")});
    addResults(s, gen, 'K', {item('K', K + "/manga/berserk-ii.2", "Berserk II")});
    assert(s.Entries().size() == 2);
    for (const auto &e : s.Entries()) assert(e.refs.size() == 1);
  }
  // Duplicado ambiguo dentro del mismo proveedor: no se fusiona con el otro.
  {
    UnifiedSearch s;
    uint64_t now = 6000;
    uint32_t gen = s.Begin(locale::Lang::En, "x", now);
    addResults(s, gen, 'P',
               {item('P', P + "/manga/1/berserk", "Berserk"),
                item('P', P + "/manga/2/berserk", "Berserk")});
    addResults(s, gen, 'K', {item('K', K + "/manga/berserk.3", "Berserk")});
    for (const auto &e : s.Entries()) assert(e.refs.size() == 1);
    assert(s.Entries().size() == 3);
  }

  // 8) Aislamiento lingüístico: proveedor ajeno al idioma se descarta.
  {
    UnifiedSearch s;
    uint64_t now = 7000;
    uint32_t gen = s.Begin(locale::Lang::Es, "berserk", now);
    Update u;
    u.kind = Update::Results;
    u.provider = 'K'; // inglés, no español
    u.generation = gen;
    u.items = {item('K', K + "/manga/berserk.1", "Berserk")};
    assert(!s.Apply(u, now + 100));
    assert(s.Entries().empty());
    assert(!locale::ProviderAllowed(locale::Lang::Es, 'K'));
    assert(!locale::ProviderAllowed(locale::Lang::En, 'R'));
    assert(!locale::ProviderAllowed(locale::Lang::Ru, 'I'));
    // GroupCandidates directo: mismo título pero proveedor de otro idioma.
    std::vector<grp::Candidate> cs;
    grp::Candidate a;
    a.provider = 'P';
    a.url = P + "/manga/1/berserk";
    a.title = "Berserk";
    cs.push_back(a);
    grp::Candidate b;
    b.provider = 'R';
    b.url = RSITE + "/titles/berserk";
    b.title = "Berserk";
    cs.push_back(b);
    auto out = grp::GroupCandidates(cs, locale::Lang::En);
    assert(out.groups.size() == 1);
    assert(out.groups[0].members.size() == 1);
    assert(out.groups[0].members[0].provider == 'P');
  }

  std::cout << "MODEL_OK bases=6 grupos=reales refs=2 portadas=ok rechazo=ok idioma=ok\n";
  return 0;
}

#pragma once
#include <string>
#include <vector>
#include <cstddef>
#include "manga_locale.h"
namespace m3 { namespace explore {
using locale::Lang;
struct Filter { int group; const char *names[6]; const char *k,*p,*l,*r; };
// Native provider taxonomy only. Empty mappings are intentionally unavailable.
// R: genres/categories observed in catalogue metadata; P prefixes type/status.
static const Filter filters[]={
{0,{"Acción","Action","Экшен","Action","Ação","Azione"},"action","Action","accion","genres=2"},
{0,{"Aventura","Adventure","Приключения","Aventure","Aventura","Avventura"},"adventure","Adventure","aventura","genres=23"},
{0,{"Comedia","Comedy","Комедия","Comédie","Comédia","Commedia"},"comedy","Comedy","comedia","genres=50"},
{0,{"Drama","Drama","Драма","Drame","Drama","Dramma"},"drama","Drama","drama","genres=11"},
{0,{"Fantasía","Fantasy","Фэнтези","Fantasy","Fantasia","Fantasy"},"fantasy","Fantasy","fantasia","genres=38"},
{0,{"Terror","Horror","Ужасы","Horreur","Terror","Horror"},"horror","Horror","horror","genres=36"},
{0,{"Misterio","Mystery","Мистика","Mystère","Mistério","Mistero"},"mystery","Mystery","misterio","genres=19"},
{0,{"Psicológico","Psychological","Психология","Psychologique","Psicológico","Psicologico"},"psychological","Psychological","psicologico","genres=24"},
{0,{"Romance","Romance","Романтика","Romance","Romance","Romantico"},"romance","Romance","romance","genres=25"},
{0,{"Ciencia ficción","Science fiction","Научная фантастика","Science-fiction","Ficção científica","Fantascienza"},"sci-fi","Sci-Fi","ciencia-ficcion","genres=20"},
{0,{"Vida cotidiana","Slice of life","Повседневность","Tranche de vie","Cotidiano","Vita quotidiana"},"slice-of-life","Slice of Life","recuentos-de-la-vida","genres=21"},
{0,{"Deportes","Sports","Спорт","Sport","Esportes","Sport"},"sports","Sports","deporte","genres=32"},
{0,{"Sobrenatural","Supernatural","Сверхъестественное","Surnaturel","Sobrenatural","Soprannaturale"},"supernatural","Supernatural","sobrenatural","genres=27"},
{0,{"Suspense","Thriller","Триллер","Thriller","Suspense","Thriller"},"","Thriller","thriller","genres=35"},
{0,{"Tragedia","Tragedy","Трагедия","Tragédie","Tragédia","Tragedia"},"tragedy","Tragedy","tragedia","genres=34"},
{0,{"Crimen","Crime","Криминал","Crime","Crime","Crimine"},"","","crimen","categories=36"},
{0,{"Filosófico","Philosophical","Философия","Philosophique","Filosófico","Filosofico"},"","","philosophical",""},
{0,{"Histórico","Historical","История","Historique","Histórico","Storico"},"historical","Historical","historia","genres=13"},
{0,{"Detectives","Detective","Детектив","Détective","Detetive","Detective"},"","Police","policiaco","genres=8"},
{1,{"Isekai","Isekai","Исекай","Isekai","Isekai","Isekai"},"isekai","Isekai","isekai","categories=115"},
{1,{"Artes marciales","Martial arts","Боевые искусства","Arts martiaux","Artes marciais","Arti marziali"},"martial-arts","Martial Arts","artes-marciales","genres=3"},
{1,{"Mecha","Mecha","Меха","Mecha","Mecha","Mecha"},"mecha","Mecha","mecha",""},
{1,{"Médico","Medical","Медицина","Médical","Médico","Medico"},"medical","","medical","categories=17"},
{1,{"Música","Music","Музыка","Musique","Música","Musica"},"music","Music","musica","categories=39"},
{1,{"Vida escolar","School life","Школьники","Vie scolaire","Vida escolar","Vita scolastica"},"school-life","School","vida-escolar","genres=39"},
{1,{"Magia","Magic","Магия","Magie","Magia","Magia"},"","Magic","magia","categories=22"},
{1,{"Demonios","Demons","Демоны","Démons","Demônios","Demoni"},"","Demons","demonios","categories=15"},
{1,{"Vampiros","Vampires","Вампиры","Vampires","Vampiros","Vampiri"},"","Vampire","vampiros",""},
{1,{"Superpoderes","Super powers","Супер силы","Super-pouvoirs","Superpoderes","Superpoteri"},"super-power","Super Power","superpoderes",""},
{1,{"Superhéroes","Superheroes","Супер герои","Super-héros","Super-heróis","Supereroi"},"","","superhero","categories=95"},
{1,{"Supervivencia","Survival","Выживание","Survie","Sobrevivência","Sopravvivenza"},"survival","","supervivencia","categories=41"},
{1,{"Viajes en el tiempo","Time travel","Путешествия во времени","Voyage temporel","Viagem no tempo","Viaggio nel tempo"},"time-travel","","","categories=43"},
{1,{"Reencarnación","Reincarnation","Реинкарнация","Réincarnation","Reencarnação","Reincarnazione"},"reincarnation","","reencarnacion","categories=13"},
{1,{"Cocina","Cooking","Кулинария","Cuisine","Culinária","Cucina"},"cooking","","gourmet","categories=16"},
{1,{"Militar","Military","Армия","Militaire","Militar","Militare"},"","Military","militar","categories=51"},
{1,{"Guerra","War","Война","Guerre","Guerra","Guerra"},"","","guerra",""},
{1,{"Parodia","Parody","Пародия","Parodie","Paródia","Parodia"},"","Parody","parodia","categories=85"},
{1,{"Espacio","Space","Космос","Espace","Espaço","Spazio"},"","Space","","categories=76"},
{1,{"Wuxia","Wuxia","Уся","Wuxia","Wuxia","Wuxia"},"","","wuxia",""},
{1,{"Videojuegos","Video games","Видеоигры","Jeux vidéo","Videogames","Videogiochi"},"","Game","realidad-virtual","categories=35"},
{1,{"Cyberpunk","Cyberpunk","Киберпанк","Cyberpunk","Cyberpunk","Cyberpunk"},"","","ciberpunk",""},
{1,{"Apocalipsis","Apocalypse","Апокалипсис","Apocalypse","Apocalipse","Apocalisse"},"","","apocaliptico","categories=50"},
{1,{"Oeste","Western","Вестерн","Western","Faroeste","Western"},"","","oeste","categories=56"},
{1,{"Familia","Family","Семья","Famille","Família","Famiglia"},"","","familia",""},
{1,{"Amistad","Friendship","Дружба","Amitié","Amizade","Amicizia"},"","","","categories=67"},
{1,{"Venganza","Revenge","Месть","Vengeance","Vingança","Vendetta"},"","","","categories=79"},
{1,{"Zombis","Zombies","Зомби","Zombies","Zumbis","Zombie"},"","","","categories=14"},
{1,{"Distopía","Dystopia","Антиутопия","Dystopie","Distopia","Distopia"},"","","","categories=49"},
{1,{"Postapocalíptico","Post-apocalyptic","Постапокалиптика","Post-apocalyptique","Pós-apocalíptico","Post-apocalittico"},"","","","genres=22"},
{1,{"Política","Politics","Политика","Politique","Política","Politica"},"","","","categories=87"},
{1,{"Samuráis","Samurai","Самураи","Samouraïs","Samurais","Samurai"},"","Samurai","",""},
{1,{"Coches","Cars","Машины","Voitures","Carros","Auto"},"","Cars","",""},
{1,{"Protagonista poderoso","Overpowered protagonist","ГГ имба","Protagoniste puissant","Protagonista poderoso","Protagonista potente"},"overpowered-mc","","","categories=110"},
{1,{"Mazmorras","Dungeons","Подземелья","Donjons","Masmorras","Dungeon"},"","","","categories=86"},
{1,{"Monstruos","Monsters","Монстры","Monstres","Monstros","Mostri"},"","","","categories=38"},
{1,{"Amnesia","Amnesia","Амнезия","Amnésie","Amnésia","Amnesia"},"","","","categories=121"},
{2,{"Seinen","Seinen","Сэйнэн","Seinen","Seinen","Seinen"},"seinen","Seinen","seinen","genres=33"},
{2,{"Shounen","Shounen","Сёнэн","Shounen","Shounen","Shounen"},"shounen","Shounen","shounen","genres=30"},
{2,{"Shoujo","Shoujo","Сёдзё","Shoujo","Shoujo","Shoujo"},"shoujo","Shoujo","shoujo","genres=28"},
{2,{"Josei","Josei","Дзёсэй","Josei","Josei","Josei"},"josei","Josei","josei","genres=9"},
{2,{"Infantil","Kids","Кодомо","Enfants","Infantil","Bambini"},"","Kids","ninos","genres=15"},
{3,{"Manga","Manga","Манга","Manga","Mangá","Manga"},"","type:manga","",""},
{3,{"Manhua","Manhua","Маньхуа","Manhua","Manhua","Manhua"},"manhua","type:manhua","",""},
{3,{"Manhwa","Manhwa","Манхва","Manhwa","Manhwa","Manhwa"},"manhwa","","",""},
{3,{"Webtoon","Webtoon","Вебтун","Webtoon","Webtoon","Webtoon"},"webtoon","","","categories=5"},
{3,{"One shot","One shot","Сингл","One shot","One shot","One shot"},"one-shot","type:one-shot","","categories=11"},
{3,{"4 viñetas","4-koma","Ёнкома","4-koma","4-koma","4-koma"},"4-koma","","",""},
{3,{"Artbook","Artbook","Артбук","Artbook","Artbook","Artbook"},"artbook","","",""},
{3,{"Novela","Novel","Роман","Roman","Romance literário","Romanzo"},"","type:novel","",""},
{3,{"A color","Full color","В цвете","En couleur","Colorido","A colori"},"","","","categories=6"},
{3,{"Premiados","Award winning","Награды","Primés","Premiados","Premiati"},"award-winning","","",""},
{4,{"En publicación","Publishing","Выходит","En cours","Em publicação","In corso"},"","status:publishing","",""},
{4,{"Finalizados","Finished","Завершено","Terminé","Finalizado","Concluso"},"","status:finished","",""},
{4,{"En pausa","On hiatus","На паузе","En pause","Em pausa","In pausa"},"","status:on hiatus","",""},
{4,{"Cancelados","Discontinued","Прекращено","Abandonné","Cancelado","Interrotto"},"","status:discontinued","",""},
{4,{"Próximamente","Not yet published","Анонс","À venir","Em breve","In arrivo"},"","status:not yet published","",""},
};
inline const char* mapping(const Filter&f,char p){return p=='K'?f.k:p=='P'?f.p:p=='L'?f.l:p=='R'?f.r:"";}
inline std::string escape(const std::string&s){ static const char h[]="0123456789ABCDEF";std::string o;for(unsigned char c:s){if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')o+=c;else{o+='%';o+=h[c>>4];o+=h[c&15];}}return o;}
inline std::string url(const Filter&f,char p,int page){if(page<1||page>500)return {};std::string v=mapping(f,p);if(v.empty())return {};std::string n=std::to_string(page);if(p=='K')return "https://mangakatana.com/genre/"+escape(v)+"/page/"+n;if(p=='P'){auto colon=v.find(':');std::string key=colon==std::string::npos?"genre":v.substr(0,colon);if(key!="genre"&&key!="type"&&key!="status")return {};return "https://mangapill.com/search?"+key+"="+escape(colon==std::string::npos?v:v.substr(colon+1))+"&page="+n;}if(p=='L')return "https://www.leercapitulo.co/manga/?genre="+escape(v)+"&page="+n;if(p=='R')return "https://api.remanga.org/api/v2/search/catalog/?"+v+"&page="+n+"&count=30";return {};}
inline bool available(const Filter&f,Lang content){return (content==Lang::En&&(*f.k||*f.p))||(content==Lang::Es&&*f.l)||(content==Lang::Ru&&*f.r);}
inline const char* label(const Filter&f,Lang ui){return f.names[(int)ui];}
inline std::size_t count(){return sizeof(filters)/sizeof(filters[0]);}
} }

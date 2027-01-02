#pragma once
#include "manga_locale.h"
#include <cstring>
namespace m3 {
locale::Lang UiLanguage();
namespace readercopy {
using locale::Lang;
struct Entry { const char *en,*es,*ru,*fr,*pt,*it; };
// English keys preserve legacy wording. Existing language order is unchanged.
// Localize presentation only: never paths, metadata, action IDs or log fields.
static const Entry kEntries[] = {
 {"book style customization","Estilo del libro","Стиль книги","Style du livre","Estilo do livro","Stile del libro"},
 {"(PDF fixed)","(diseño fijo)","(фикс. макет)","(mise en page fixe)","(layout fixo)","(layout fisso)"},
 {"(fixed layout)","(diseño fijo)","(фикс. макет)","(mise en page fixe)","(layout fixo)","(layout fisso)"},
 {"go to page","Ir a página","К странице","Aller à la page","Ir à página","Vai a pagina"},
 {"(single page)","(una página)","(одна страница)","(une page)","(uma página)","(una pagina)"},
 {"Pg %d / %d >","Pág. %d / %d >","Стр. %d / %d >","P. %d / %d >","Pág. %d / %d >","Pag. %d / %d >"},
 {"Pg %d / %d","Pág. %d / %d","Стр. %d / %d","P. %d / %d","Pág. %d / %d","Pag. %d / %d"},
 {"clock format","Formato del reloj","Формат часов","Format horaire","Formato do relógio","Formato orario"},
 {"24h Format","24 horas","24 часа","24 heures","24 horas","24 ore"},
 {"12h Format","12 horas","12 часов","12 heures","12 horas","12 ore"},
 {"time remaining","Tiempo restante","Осталось времени","Temps restant","Tempo restante","Tempo restante"},
 {"on","Sí","Вкл.","Oui","Sim","Sì"},
 {"off","No","Выкл.","Non","Não","No"},
 {"book information","Información del libro","О книге","Infos du livre","Dados do livro","Info sul libro"},
 {"open >","Abrir >","Открыть >","Ouvrir >","Abrir >","Apri >"},
 {"index","Índice","Оглавление","Sommaire","Índice","Indice"},
 {"(open selected book)","(abrir libro)","(открыть книгу)","(ouvrir le livre)","(abrir livro)","(apri libro)"},
 {"(not available)","(no disponible)","(недоступно)","(indisponible)","(indisponível)","(non disponibile)"},
 {"bookmarks","Marcadores","Закладки","Signets","Marcadores","Segnalibri"},
 {"(PDF disabled)","(no disponibles)","(недоступны)","(indisponibles)","(indisponíveis)","(non disponibili)"},
 {"reading mode","Modo de lectura","Режим чтения","Mode de lecture","Modo de leitura","Modalità lettura"},
 {"handedness","Mano dominante","Ведущая рука","Main dominante","Mão dominante","Mano dominante"},
 {"Left-handed","Zurdo","Левша","Gaucher","Canhoto","Mancino"},
 {"Right-handed","Diestro","Правша","Droitier","Destro","Destrimane"},
 {"reading direction","Sentido de lectura","Направление чтения","Sens de lecture","Sentido de leitura","Direzione lettura"},
 {"Right to left","Derecha a izquierda","Справа налево","Droite à gauche","Direita para esquerda","Da destra a sinistra"},
 {"Left to right","Izquierda a derecha","Слева направо","Gauche à droite","Esquerda para direita","Da sinistra a destra"},
 {"wide top screen","Pantalla superior HD","Широкий верхний экран","Écran supérieur HD","Tela superior HD","Schermo superiore HD"},
 {"back","Atrás","Наз.","Ret.","Volta","Ind."},
 {"library","Bibliot.","Манга","Biblio.","Biblio.","Libr."},
 {"next","Sig.","Дал.","Suiv.","Seg.","Av."},
 {"prev","Ant.","Пр.","Préc.","Ant.","Prec."},
 {"first","Inicio","Нач.","Déb.","Início","Inizio"},
 {"reopen book to","Reabre el libro para","Откройте книгу снова,","Rouvrez le livre pour","Reabra o livro para","Riapri il libro per"},
 {"apply changes","aplicar cambios","чтобы применить изменения","appliquer les changements","aplicar alterações","applicare le modifiche"},
 {"Style settings unavailable for fixed-layout books","Estilo no disponible en diseño fijo","Стиль недоступен для фикс. макета","Style indisponible en mise en page fixe","Estilo indisponível em layout fixo","Stile non disponibile in layout fisso"},
 {"This book has only one page","Este libro solo tiene una página","В книге только одна страница","Ce livre n'a qu'une page","Este livro tem apenas uma página","Il libro ha una sola pagina"},
 {"Index unavailable for this book","Índice no disponible","Оглавление недоступно","Sommaire indisponible","Índice indisponível","Indice non disponibile"},
 {"Bookmarks unavailable for PDF","Marcadores no disponibles","Закладки недоступны","Signets indisponibles","Marcadores indisponíveis","Segnalibri non disponibili"},
 {"cancel","Cancelar","Отмена","Annuler","Cancelar","Annulla"},
 {"go","Ir","ОК","Aller","Ir","Vai"},
 {"CBZ page unavailable","Página CBZ no disponible","Страница CBZ недоступна","Page CBZ indisponible","Página CBZ indisponível","Pagina CBZ non disponibile"},
 {"page %d","página %d","страница %d","page %d","página %d","pagina %d"},
 {"Page request cancelled","Petición cancelada","Запрос отменён","Requête annulée","Pedido cancelado","Richiesta annullata"},
 {"page exceeds safe size","Página supera el límite seguro","Страница слишком велика","Page trop grande","Página excede tamanho seguro","Pagina supera il limite sicuro"},
 {"image decode failed","No se pudo leer la imagen","Ошибка декодирования","Échec du décodage","Falha ao decodificar imagem","Errore decodifica immagine"},
 {"Change page or return to library","Cambia de página o vuelve","Смените страницу или вернитесь","Change de page ou reviens","Mude a página ou volte","Cambia pagina o torna indietro"},
 {"use L/R or B to leave","L/R: página · B: salir","L/R: страница · B: выход","L/R : page · B : quitter","L/R: página · B: sair","L/R: pagina · B: esci"},
 {"Loading page %d / %d...","Cargando página %d / %d...","Загрузка %d / %d...","Chargement %d / %d...","Carregando %d / %d...","Caricamento %d / %d..."},
 {"Page error %d / %d","Error página %d / %d","Ошибка страницы %d / %d","Erreur page %d / %d","Erro página %d / %d","Errore pagina %d / %d"},
 {"Preparing pages %d / %d","Preparando páginas %d / %d","Подготовка %d / %d","Préparation %d / %d","Preparando %d / %d","Preparazione %d / %d"},
 {"opening","Abriendo","Открытие","Ouverture","Abrindo","Apertura"},
 {"not started","No iniciado","Не начато","Non commencé","Não iniciado","Non iniziato"},
 {"finished ","Terminado ","Прочитано ","Terminé ","Concluído ","Finito "},
 {"%u%% read","%u%% leído","%u%% прочитано","%u%% lu","%u%% lido","%u%% letto"},
 {"(untitled)","(sin título)","(без названия)","(sans titre)","(sem título)","(senza titolo)"},
 {"(unknown)","(desconocido)","(неизвестно)","(inconnu)","(desconhecido)","(sconosciuto)"},
 {"title","Título","Название","Titre","Título","Titolo"},
 {"author","Autor","Автор","Auteur","Autor","Autore"},
 {"series","Serie","Серия","Série","Série","Serie"},
 {"language","Idioma","Язык","Langue","Idioma","Lingua"},
 {"format","Formato","Формат","Format","Formato","Formato"},
 {"page","Página","Страница","Page","Página","Pagina"},
 {"pages","Páginas","Страницы","Pages","Páginas","Pagine"},
 {"chapters","Capítulos","Главы","Chapitres","Capítulos","Capitoli"},
 {"last read","Última lectura","Послед. чтение","Dernière lecture","Última leitura","Ultima lettura"},
 {"status","Estado","Статус","État","Estado","Stato"},
 {"time read","Tiempo leído","Время чтения","Temps de lecture","Tempo de leitura","Tempo di lettura"},
 {"sessions","Sesiones","Сеансы","Sessions","Sessões","Sessioni"},
 {"pages read","Páginas leídas","Прочитано стр.","Pages lues","Páginas lidas","Pagine lette"},
 {"publisher","Editorial","Издательство","Éditeur","Editora","Editore"},
 {"published","Publicación","Издано","Publication","Publicação","Pubblicazione"},
 {"subjects","Temas","Темы","Sujets","Temas","Argomenti"},
 {"description","Descripción","Описание","Description","Descrição","Descrizione"},
 {"page %d/%d    X: toggle finished","Pág. %d/%d   X: leído/no leído","Стр. %d/%d   X: прочитано","P. %d/%d   X: lu/non lu","Pág. %d/%d   X: lido/não lido","Pag. %d/%d   X: letto/non letto"},

 {"index (~)","Índice (~)","Оглавление (~)","Sommaire (~)","Índice (~)","Indice (~)"},
 {"index (approx)","Índice (aprox.)","Оглавление (прибл.)","Sommaire (approx.)","Índice (aprox.)","Indice (circa)"},
 {"Pg %d/%d","Pág. %d/%d","Стр. %d/%d","P. %d/%d","Pág. %d/%d","Pag. %d/%d"},

 {"Network or decode failed","Error de red o imagen","Сбой сети или декодирования","Erreur réseau ou image","Erro de rede ou imagem","Errore di rete o immagine"},
 {"unable to open CBZ archive","No se pudo abrir el CBZ","Не удалось открыть CBZ","Impossible d'ouvrir le CBZ","Não foi possível abrir o CBZ","Impossibile aprire il CBZ"},
 {"unable to reopen CBZ archive","No se pudo reabrir el CBZ","Не удалось заново открыть CBZ","Impossible de rouvrir le CBZ","Não foi possível reabrir o CBZ","Impossibile riaprire il CBZ"},
 {"no supported image entries found in CBZ","CBZ sin imágenes compatibles","Нет подходящих изображений","Aucune image compatible","Sem imagens compatíveis","Nessuna immagine compatibile"},
 {"zip entry info read failed","Error al leer el ZIP","Ошибка чтения ZIP","Erreur de lecture ZIP","Erro ao ler o ZIP","Errore lettura ZIP"},
 {"zip entry locate failed","No se encontró la entrada ZIP","Запись ZIP не найдена","Entrée ZIP introuvable","Entrada ZIP não encontrada","Voce ZIP non trovata"},
 {"zip entry CRC mismatch","ZIP dañado (CRC)","Ошибка CRC ZIP","ZIP corrompu (CRC)","ZIP corrompido (CRC)","ZIP danneggiato (CRC)"},
 {"zip entry size or close mismatch","ZIP incompleto o dañado","ZIP повреждён","ZIP incomplet ou corrompu","ZIP incompleto ou corrompido","ZIP incompleto o danneggiato"},
 {"zip entry CRC or close mismatch","ZIP incompleto o dañado","ZIP повреждён","ZIP incomplet ou corrompu","ZIP incompleto ou corrompido","ZIP incompleto o danneggiato"},
 {"zip entry buffer unavailable","Memoria insuficiente","Недостаточно памяти","Mémoire insuffisante","Memória insuficiente","Memoria insufficiente"},
 {"CBZ bitmap buffer unavailable","Memoria insuficiente","Недостаточно памяти","Mémoire insuffisante","Memória insuficiente","Memoria insufficiente"},
 {"webp RGB565 buffer unavailable","Memoria insuficiente","Недостаточно памяти","Mémoire insuffisante","Memória insuficiente","Memoria insufficiente"},
 {"webp decode buffer unavailable","Memoria insuficiente","Недостаточно памяти","Mémoire insuffisante","Memória insuficiente","Memoria insufficiente"},
 {"scale buffer unavailable","Memoria insuficiente","Недостаточно памяти","Mémoire insuffisante","Memória insuficiente","Memoria insufficiente"},
 {"bitmap copy buffer unavailable","Memoria insuficiente","Недостаточно памяти","Mémoire insuffisante","Memória insuficiente","Memoria insufficiente"},
 {"zip entry rejected by size limits","Entrada ZIP demasiado grande","Запись ZIP слишком велика","Entrée ZIP trop grande","Entrada ZIP muito grande","Voce ZIP troppo grande"},
 {"invalid CBZ RGB565 geometry","Dimensiones de imagen inválidas","Неверные размеры изображения","Dimensions invalides","Dimensões inválidas","Dimensioni non valide"},
 {"invalid bitmap size","Dimensiones de imagen inválidas","Неверные размеры изображения","Dimensions invalides","Dimensões inválidas","Dimensioni non valide"},
 {"in-place bitmap scaling unavailable","Escala no disponible","Масштаб недоступен","Échelle indisponible","Escala indisponível","Scala non disponibile"},
 {"empty image buffer","Imagen vacía","Пустое изображение","Image vide","Imagem vazia","Immagine vuota"},
 {"invalid webp dimensions","Dimensiones WebP no válidas","Неверные размеры WebP","Dimensions WebP invalides","Dimensões WebP inválidas","Dimensioni WebP non valide"},
 {"webp exceeds safe size","WebP excede el límite seguro","WebP слишком велик","WebP dépasse la taille sûre","WebP excede tamanho seguro","WebP supera il limite sicuro"},
 {"webp decode failed","Error al leer WebP","Ошибка декодирования WebP","Échec du décodage WebP","Erro ao decodificar WebP","Errore decodifica WebP"},
 {"stbi_info failed","Error al leer datos de imagen","Ошибка чтения данных картинки","Erreur de lecture image","Erro ao ler dados da imagem","Errore lettura dati immagine"},
 {"stbi_load failed","Error al cargar imagen","Ошибка загрузки изображения","Erreur de chargement image","Erro ao carregar imagem","Errore caricamento immagine"},
 {"Invalid image format","Formato de imagen no válido","Неверный формат изображения","Format d'image invalide","Formato de imagem inválido","Formato immagine non valido"},
 {"Invalid image data","Imagen dañada","Повреждённое изображение","Image corrompue","Imagem corrompida","Immagine danneggiata"},
 {"Invalid image size","Dimensiones no válidas","Неверный размер изображения","Dimensions invalides","Dimensões inválidas","Dimensioni non valide"},
 {"Not enough memory","Memoria insuficiente","Недостаточно памяти","Mémoire insuffisante","Memória insuficiente","Memoria insufficiente"},
 {"Image too large","Imagen demasiado grande","Изображение слишком велико","Image trop grande","Imagem demasiado grande","Immagine troppo grande"},
 {"Unsupported WebP image","WebP no compatible","WebP не поддерживается","WebP non pris en charge","WebP não suportado","WebP non supportato"},
 {"Page read error","Error al leer la página","Ошибка чтения страницы","Erreur de lecture de page","Erro ao ler a página","Errore lettura pagina"},

};
inline const char* Text(Lang lang,const char* key) {
 for(const auto&e:kEntries) if(std::strcmp(e.en,key)==0) return lang==Lang::Es?e.es:lang==Lang::Ru?e.ru:lang==Lang::Fr?e.fr:lang==Lang::PtBr?e.pt:lang==Lang::It?e.it:e.en;
 return key;
}
inline const char* Current(bool cbz,const char* key) {return cbz?Text(UiLanguage(),key):key;}
// Decoder/library messages are retained verbatim in diagnostic logs. The
// on-screen copy is bounded and translated even for an unfamiliar exception.
inline const char* ErrorText(Lang lang,const char* reason) {
 struct Alias {const char *raw,*label;};
 static const Alias aliases[]={
  {"unknown image file format","Invalid image format"},
  {"not a png image (wrong signature)","Invalid image format"},
  {"invalid image dimensions","Invalid image size"},
  {"invalid mupdf image pixmap","Invalid image data"},
  {"image->get_pixmap failed","Invalid image data"},
  {"fz_new_context failed","Not enough memory"},
  {"DC-only JPEG header mismatch","Invalid image data"},
  {"unsupported oversized online image","Image too large"},
  {"oversized online JPEG sampling mismatch","Image too large"},
  {"webp decoder config","Unsupported WebP image"},
  {"webp decoder unavailable","Unsupported WebP image"},
  {"invalid decode parameters","Invalid image data"}
 };
 if(!reason||!*reason)return Text(lang,"Page read error");
 for(const auto&a:aliases)if(std::strcmp(a.raw,reason)==0)return Text(lang,a.label);
 for(const auto&e:kEntries)if(std::strcmp(e.en,reason)==0)return Text(lang,e.en);
 return Text(lang,"Page read error");
}
inline const char* CurrentError(bool cbz,const char* reason) {
 return cbz?ErrorText(UiLanguage(),reason):reason;
}
} // namespace readercopy
} // namespace m3

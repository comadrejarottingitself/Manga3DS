// Central translation table (R08A/R08B). UI strings only; never URLs, storage keys or provider titles.
// Columns: Spanish (key), English, Russian. Russian is complete since R08B (Jo/jo included).
// Spanish keys stay ASCII; Russian uses UTF-8 Cyrillic rendered by manga_type.h.
#pragma once
#include "manga_locale.h"
#include <cstring>
#include <string>
#include <vector>

namespace m3 {
namespace locale {

struct TextEntry { const char *es; const char *en; const char *ru; };

static const bool kRussianReady = true;

static const TextEntry kTextEntries[] = {
  {"Inicio", "Home", "Главная"},
  {"Buscar", "Search", "Поиск"},
  {"Historial", "History", "История"},
  {"Ajustes", "Settings", "Опции"},
  {"Buscar manga...", "Search manga...", "Поиск манги..."},
  {"Buscar manga", "Search manga", "Поиск манги"},
  {"Seguir leyendo", "Continue reading", "Продолжить чтение"},
  {"Guardados", "Saved", "Сохранённые"},
  {"Favoritos","Favorites","Избранное"},
  {"Repetir tutorial","Replay tutorial","Повторить обучение"},
  {"Licencias de terceros","Third Party Licenses","Сторонние лицензии"},
  {"Licencias","Licenses","Лицензии"},
  {"B Indice","B Index","B Список"},
  {"Copyright y licencias","Copyright and licenses","Авторские права и лицензии"},
  {"Autores y atribucion","Authors and attribution","Авторы и атрибуция"},
  {"Avisos de terceros","Third-party notices","Уведомления третьих сторон"},
  {"Licencia del proyecto","Project license","Лицензия проекта"},
  {"Codigo fuente correspondiente","Corresponding source","Соответствующий исходный код"},
  {"Documento no disponible. Consulta el paquete de codigo fuente.","Document unavailable. See the corresponding source package.","Документ недоступен. См. пакет исходного кода."},
  {"L Anterior","L Previous","L Назад"},
  {"B Volver","B Back","B Назад"},
  {"A Siguiente","A Next","A Далее"},
  {"Y Eliminar","Y Delete","Y Удалить"},
  {"A Cambiar","A Change","A Изменить"},
  {"A Continuar","A Continue","A Продолжить"},
  {"A Abrir","A Open","A Открыть"},
  {"A Leer","A Read","A Читать"},
  {"A  Leer","A Read","A Читать"},
  {"Y Descargar","Y Download","Y Загрузить"},
  {"Descarga completada","Download complete","Загрузка завершена"},
  {"X Buscar manga","X Search manga","X Поиск манги"},
  {"Explorar", "Explore", "Обзор"},
  {"Novedades / MangaPill", "Latest / MangaPill", "Новинки / MangaPill"},
  {"Novedades / MangaKatana", "Latest / MangaKatana", "Новинки / MangaKatana"},
  {"Fuente   /   ", "Source   /   ", "Источник   /   "},
  {"Abrir guardados", "Open saved", "Открыть сохранённые"},
  {"Comprobar fuentes", "Check sources", "Проверить источники"},
  {"Logs de prueba   /   ", "Debug logs   /   ", "Логи отладки   /   "},
  {"Salir de Manga3DS", "Exit Manga3DS", "Выход из Manga3DS"},
  {"Resultados", "Results", "Результаты"},
  {"Descargas", "Downloads", "Загрузки"},
  {"X  Buscar manga", "X  Search manga", "X  Поиск манги"},
  {"Sin capitulos", "No chapters", "Глав нет"},
  {"Pulsa X para buscar una serie", "Press X to search for a series", "Нажмите X для поиска серии"},
  {"A Cambiar   B Inicio   START Salir", "A Change   B Home   START Exit", "A Изменить   B Главная   START Выход"},
  {"Y Eliminar   A Abrir   L/R Pestanas", "Y Delete   A Open   L/R Tabs", "Y Удалить   A Открыть   L/R Вкладки"},
  {"A Continuar   Y Capitulos   B Atras", "A Resume   Y Chapters   B Back", "A Продолжить   Y Главы   B Назад"},
  {"L/R Pestanas   X Buscar   A Abrir   B Atras", "L/R Tabs   X Search   A Open   B Back", "L/R Вкладки   X Поиск   A Открыть   B Назад"},
  {"B  Cancelar", "B  Cancel", "B  Отмена"},
  {"A  Elegir    B  Atras", "A  Select    B  Back", "A  Выбрать    B  Назад"},
  {"A / B  Volver", "A / B  Back", "A / B  Назад"},
  {"Volver", "Back", "Назад"},
  {"A Seleccionar / B Volver", "A Select / B Back", "A Выбрать / B Назад"},
  {"A  Seleccionar", "A  Select", "A  Выбрать"},
  {"Eliminar descarga", "Delete download", "Удалить загрузку"},
  {"Eliminar capitulo", "Delete chapter", "Удалить главу"},
  {"Eliminar serie", "Delete series", "Удалить серию"},
  {"Cancelar", "Cancel", "Отмена"},
  {"Confirmar", "Confirm", "Подтвердить"},
  {"Eliminar", "Delete", "Удалить"},
  {"Capitulos", "Chapters", "Главы"},
  {"Buscando capitulos", "Finding chapters", "Поиск глав"},
  {"Buscando", "Searching", "Поиск"},
  {"Abriendo", "Opening", "Открытие"},
  {"Descargando", "Downloading", "Загрузка"},
  {"Guardada", "Saved", "Сохранено"},
  {"+ Guardar", "+ Save", "+ Сохранить"},
  {"A  Leer     Y  Descargar", "A  Read     Y  Download", "A  Читать     Y  Скачать"},
  {"L/R 30   X Guardar serie   START Salir", "L/R 30   X Save series   START Exit", "L/R 30   X Сохранить серию   START Выход"},
  {"En la consola", "On console", "На устройстве"},
  {"No se pudo guardar el historial.", "Could not save history.", "Не удалось сохранить историю."},
  {"No se pudo iniciar la red.", "Could not start network.", "Не удалось запустить сеть."},
  {"Tiempo agotado al abrir el capitulo.", "Chapter open timed out.", "Время ожидания главы истекло."},
  {"Sin resultados en ", "No results on ", "Нет результатов в "},
  {"No hay paginas compatibles. Prueba otra fuente.", "No compatible pages. Try another source.", "Нет подходящих страниц. Попробуйте другой источник."},
  {"No hay paginas compatibles.", "No compatible pages.", "Нет подходящих страниц."},
  {"Error al crear el CBZ en la SD.", "Could not create CBZ on SD.", "Не удалось создать CBZ на SD."},
  {"Capitulo mayor de 512 MiB.", "Chapter exceeds 512 MiB.", "Глава больше 512 МиБ."},
  {"No se pudo crear la pagina.", "Could not create page.", "Не удалось создать страницу."},
  {"Error de escritura. Comprueba la SD.", "Write error. Check SD card.", "Ошибка записи. Проверьте SD-карту."},
  {"No se pudo cerrar el archivo.", "Could not close file.", "Не удалось закрыть файл."},
  {"Error al guardar el capitulo.", "Could not save chapter.", "Не удалось сохранить главу."},
  {"No se pudo guardar el marcador.", "Could not save bookmark.", "Не удалось сохранить закладку."},
  {"Serie guardada", "Series saved", "Серия сохранена"},
  {"Serie retirada", "Series removed", "Серия удалена"},
  {"Error al guardar", "Save error", "Ошибка сохранения"},
  {"Paginacion distinta", "Different pagination", "Другое число страниц"},
  {"Abrir desde la primera pagina", "Open from first page", "Открыть с первой страницы"},
  {"A  Abrir    B  Cancelar", "A  Open    B  Cancel", "A  Открыть    B  Отмена"},
  {"Otra fuente / Capitulo ", "Other source / Chapter ", "Другой источник / Глава "},
  {"No se pudo reanudar. Usa Y para ver capitulos.", "Could not resume. Press Y for chapters.", "Не удалось продолжить. Нажмите Y для глав."},
  {"Paginacion distinta. Usa Y para ver capitulos.", "Different pagination. Press Y for chapters.", "Число страниц другое. Нажмите Y для глав."},
  {"No se pudo guardar la pagina.", "Could not save page.", "Не удалось сохранить страницу."},
  {"No se pudo guardar el capitulo.", "Could not save chapter.", "Не удалось сохранить главу."},
  {"No se pudo abrir el CBZ. Codigo ", "Could not open CBZ. Code ", "Не удалось открыть CBZ. Код "},
  {"Sin capitulos disponibles.", "No chapters available.", "Нет доступных глав."},
  {"Error al actualizar historial.", "Could not update history.", "Ошибка обновления истории."},
  {"Tamano no disponible", "Size unavailable", "Размер неизвестен"},
  {"Archivos eliminados: ", "Files deleted: ", "Удалено файлов: "},
  {"Tamano eliminado: ", "Deleted size: ", "Удалённый объём: "},
  {"Algunos archivos no se pudieron eliminar.", "Some files could not be deleted.", "Некоторые файлы не удалось удалить."},
  {"Error de escritura", "Write error", "Ошибка записи"},
  {"Pulsa X en Capitulos para guardar una serie.", "Press X in Chapters to save a series.", "Нажмите X в Главах, чтобы сохранить серию."},
  {"Falta el archivo en la SD.", "File missing from SD.", "Файл отсутствует на SD."},
  {"Falta el indice de esta serie.", "Series index missing.", "Индекс серии отсутствует."},
  {"No se pudo identificar el capitulo.", "Could not identify chapter.", "Не удалось определить главу."},
  {"Fin de los capitulos disponibles", "End of available chapters", "Конец доступных глав"},
  {"Primer capitulo", "First chapter", "Первая глава"},
  {"No se pudo abrir el capitulo.", "Could not open chapter.", "Не удалось открыть главу."},
  {"Cambiando fuente", "Switching source", "Смена источника"},
  {"Estado de fuentes", "Source status", "Состояние источников"},
  {"Lenta", "Slow", "Медленно"},
  {"Disponible", "Available", "Доступно"},
  {"Fallo en ", "Failed at ", "Ошибка: "},
  {"Prueba desde esta consola", "Test from this console", "Проверка с этого устройства"},
  {"Busqueda, ficha, capitulo e imagen", "Search, series, chapter and image", "Поиск, серия, глава и изображение"},
  {"Si fallan ambas, revisa el Wi-Fi.", "If both fail, check Wi-Fi.", "Если оба недоступны, проверьте Wi-Fi."},
  {"A  Repetir       B  Volver", "A  Retry       B  Back", "A  Повторить       B  Назад"},
  {"Busqueda", "Search", "Поиск"},
  {"Ficha", "Series", "Серия"},
  {"Imagen", "Image", "Изображение"},
  {"Pendiente", "Pending", "Ожидание"},
  {"Automático español", "Spanish auto", "Исп. авто"},
  {"Automático inglés", "English auto", "Англ. авто"},
  {"Todas las fuentes", "All sources", "Все источники"},
  {"LeerCapitulo", "LeerCapitulo", "LeerCapitulo"},
  {"InManga", "InManga", "InManga"},
  {"Conexion, busqueda, ficha, capitulos e imagen", "Connection, search, series, chapters and image", "Сеть, поиск, серия, главы и изображение"},
  {"Si fallan las fuentes, revisa el Wi-Fi.", "If all sources fail, check Wi-Fi.", "Если источники недоступны, проверьте Wi-Fi."},
  {"Logs: r07_http.log", "Logs: r07_http.log", "Логи: r07_http.log"},
  {"No disponible", "Unavailable", "Недоступно"},
  {"Error TLS", "TLS error", "Ошибка TLS"},
  {"Error HTTP", "HTTP error", "Ошибка HTTP"},
  {"Error de formato", "Format error", "Ошибка формата"},
  {"Error de imagen", "Image error", "Ошибка изображения"},
  {"Lectura / ", "Reader / ", "Чтение / "},
  {"Calidad / ", "Quality / ", "Качество / "},
  {"Nitidez / ", "Sharpness / ", "Резкость / "},
  {"Suave", "Soft", "Мягкая"},
  {"Alta", "Strong", "Сильная"},
  {"En linea / ", "Streaming / ", "Онлайн / "},
  {" / Ultima ", " / Last ", " / Посл. "},
  {"Libro", "Book", "Книга"},
  {"SS: supermuestreo. HD: 800 x 240.", "SS: supersampling. HD: 800 x 240.", "SS: суперсэмплинг. HD: 800 x 240."},
  {"Eco usa CPU", "Eco uses CPU", "Eco использует CPU"},
  {"Usa Auto en una consola detectada", "Use Auto on a detected system", "Используйте Авто на определённом устройстве"},
  {"Automatica", "Auto", "Авто"},
  {"Idioma / Language", "Idioma / Language", "Язык интерфейса"},
  {"Idioma del contenido / Content language", "Idioma del contenido / Content language", "Язык контента"},
  {"Fuente / Source", "Fuente / Source", "Источник"},
  {"Espanol  (LeerCapitulo, InManga)", "Espanol  (LeerCapitulo, InManga)", "Испанский  (LeerCapitulo, InManga)"},
  {"English  (MangaKatana, MangaPill)", "English  (MangaKatana, MangaPill)", "Английский  (MangaKatana, MangaPill)"},
  {"Espanol", "Espanol", "Испанский"},
  {"English", "English", "Английский"},
  {"Russian", "Russian", "Русский"},
  {"Horizontal", "Landscape", "Горизонтальный"},
  {"Tiempo agotado", "Timed out", "Время истекло"},
  {"No se pudieron cargar los capitulos.", "Could not load chapters.", "Не удалось загрузить главы."},
  {"Controles", "Controls", "Управление"},
  {"Pagina siguiente", "Next page", "След. страница"},
  {"Pagina anterior", "Previous page", "Пред. страница"},
  {"Desplazar adelante", "Scroll forward", "Прокрутка вперёд"},
  {"Desplazar atras", "Scroll back", "Прокрутка назад"},
  {"Zoom +", "Zoom +", "Масштаб +"},
  {"Zoom -", "Zoom -", "Масштаб -"},
  {"Modo de lectura", "Reading mode", "Режим чтения"},
  {"Normal", "Normal", "Обычный"},
  {"Controles personalizados", "Custom controls", "Настраиваемое управление"},
  {"Menu del lector", "Reader menu", "Меню чтения"},
  {"Capitulo siguiente", "Next chapter", "След. глава"},
  {"Capitulo anterior", "Previous chapter", "Пред. глава"},
  {"Salir del lector", "Exit reader", "Выйти из чтения"},
  {"Cruceta arriba", "D-pad up", "Крестовина вверх"},
  {"Cruceta abajo", "D-pad down", "Крестовина вниз"},
  {"Cruceta izq.", "D-pad left", "Крестовина влево"},
  {"Cruceta der.", "D-pad right", "Крестовина вправо"},
  {"Circle Pad arriba", "Circle Pad up", "Circle Pad вверх"},
  {"Circle Pad abajo", "Circle Pad down", "Circle Pad вниз"},
  {"Circle Pad izq.", "Circle Pad left", "Circle Pad влево"},
  {"Circle Pad der.", "Circle Pad right", "Circle Pad вправо"},
  {"C-Stick arriba", "C-Stick up", "C-Stick вверх"},
  {"C-Stick abajo", "C-Stick down", "C-Stick вниз"},
  {"C-Stick izq.", "C-Stick left", "C-Stick влево"},
  {"C-Stick der.", "C-Stick right", "C-Stick вправо"},
  {"(predeterminado)", "(default)", "(по умолчанию)"},
  {"Pulsa tecla...", "Press a key...", "Нажмите клавишу..."},
  {"Conflicto: ", "Conflict: ", "Конфликт: "},
  {" usado por ", " used by ", " занято: "},
  {"A: intercambiar   B/SELECT/START: cancelar", "A: swap   B/SELECT/START: cancel", "A: обменять   B/SELECT/START: отмена"},
  {"Pulsa una tecla para la acción", "Press one key for the selected action", "Нажмите клавишу для действия"},
  {"Pulsa una tecla para asignarla", "Press a key to assign it", "Нажмите клавишу для назначения"},
  {"A: asignar   X: predeterminado   START: volver", "A: assign   X: defaults   START: back", "A: назначить   X: сброс   START: назад"},
  {"A: asignar   X: predeterminado", "A: assign   X: defaults", "A: назначить   X: сброс"},
  {"START: volver", "START: back", "START: назад"},
  {" no disponible. Probando ", " unavailable. Trying ", " недоступен. Пробуем "},
  {"B  Volver", "B  Back", "B  Назад"},
  {"Red: ", "Network: ", "Сеть: "},
  {" / respuesta vacia o bloqueada", " / empty or blocked response", " / пустой или заблокированный ответ"},
  {"Pagina ", "Page ", "Страница "},
  {" sin imagen compatible. Prueba otra fuente.", " has no compatible image. Try another source.", " без совместимого изображения. Попробуйте другой источник."},
  {"Auto ", "Auto ", "Авто "},
  {"Eco ", "Eco ", "Эко "},
  {"GPU Auto", "GPU Auto", "GPU Авто"},
  {"CPU (fallback)", "CPU (fallback)", "CPU (резерв)"},
  {"Novedades / ReManga", "New releases / ReManga", "Новинки / ReManga"},
  {"Novedades / MangaLib", "New releases / MangaLib", "Новинки / MangaLib"},
  {"Ruso  (ReManga)", "Russian  (ReManga)", "Русский  (ReManga)"},
  {"Ruso  (ReManga, MangaLib)", "Russian  (ReManga, MangaLib)", "Русский  (ReManga, MangaLib)"},
  {"Automático ruso", "Automatic Russian", "Авто русский"},
  {"Contenido de pago no disponible.", "Paid content unavailable.", "Платный контент недоступен."},
  {"No hay capitulos gratuitos.", "No free chapters available.", "Нет бесплатных глав."},
  {"No se pudo leer la respuesta.", "Could not read the response.", "Не удалось прочитать ответ."},
  {"Busqueda unificada", "Unified search", "Единый поиск"},
  {"Buscando en fuentes", "Searching sources", "Поиск по источникам"},
  {"Disponible en ", "Available on ", "Доступно на "},
  {" y ", " and ", " и "},
  {"SELECT Cambiar fuente", "SELECT Switch source", "SELECT Сменить источник"},
  {"Fuente: ", "Source: ", "Источник: "},
  {"Cambiar fuente", "Switch source", "Сменить источник"},
  {"Idioma del contenido distinto", "Different content language", "Другой язык контента"},
  {"Cambiar y abrir", "Switch and open", "Сменить и открыть"},
  {"Sin resultados", "No results", "Нет результатов"},
  {"Novedades", "Latest", "Новинки"},
  {"Proveedor no disponible", "Provider unavailable", "Источник недоступен"},
  // R09-BOOKVIEW: dual-screen reading mode.
  {"Vista libro", "Book View", "Книжный вид"},
  {"Modo libro", "Book View", "Книжный режим"},
  {"Doble pantalla", "Dual Screen", "Двойной экран"},
  {"Cargando pareja", "Loading pair", "Загрузка пары"},
  // R10-MULTIDOWNLOAD: multi-select chapter list and sequential queue.
  {"Descarga multiple", "Multi-download", "Множественная загрузка"},
  {"Capitulo ", "Chapter ", "Глава "},
  {"Hechos: ", "Done: ", "Готово: "},
  {"Fallidos: ", "Failed: ", "Ошибки: "},
  {"Pendientes: ", "Pending: ", "Ожидают: "},
  {"Progreso del capitulo", "Chapter progress", "Прогресс главы"},
  {"Progreso total", "Total progress", "Общий прогресс"},
  {"Cola de descarga", "Download queue", "Очередь загрузки"},
  {"Actual: ", "Current: ", "Текущая: "},
  {"Cola secuencial: un capitulo cada vez", "Sequential queue: one chapter at a time", "Очередь: по одной главе"},
  {"Continuar descarga interrumpida", "Continue interrupted download", "Продолжить прерванную загрузку"},
  {"Reanudar", "Resume", "Продолжить"},
  {"Descartar", "Discard", "Отменить"},
  {"Sin espacio en la SD para la cola.", "Not enough SD space for the queue.", "Недостаточно места на SD для очереди."},
  {"Reintentando", "Retrying", "Повтор"},
  {"Cola pausada: se puede continuar.", "Queue paused: you can continue later.", "Очередь приостановлена: можно продолжить."},
  {"Cola terminada con errores.", "Queue finished with errors.", "Очередь завершена с ошибками."},
  {"Cola completada.", "Queue complete.", "Очередь завершена."},
  {"Marcados: ", "Marked: ", "Отмечено: "},
  {"A:Marcar X:Rango SELECT:Todo START:Nada Y:Iniciar B:Cancelar", "A:Mark X:Range SELECT:All START:None Y:Start B:Cancel", "A:Отм. X:Диап. SELECT:Все START:Нет Y:Начать B:Отмена"},
  {"Varios", "Multi", "Выбор"},
  {"Rango", "Range", "Диапазон"},
  {"Todo", "All", "Все"},
  {"Nada", "None", "Ничего"},
  {"Iniciar", "Start", "Начать"},
  {"Ningun capitulo seleccionado.", "No chapter selected.", "Глава не выбрана."},
  {"Toca aqui o B  Cancelar", "Tap here or B  Cancel", "Нажмите сюда или B  Отмена"},
};
static const size_t kTextEntryCount = sizeof(kTextEntries) / sizeof(kTextEntries[0]);

inline const TextEntry *Entries(size_t &count) { count = kTextEntryCount; return kTextEntries; }

inline const char *TextFor(Lang lang, const TextEntry &e) {
  if (lang == Lang::Ru) return (e.ru && e.ru[0]) ? e.ru : e.en;
  if (lang == Lang::En) return e.en;
  return e.es;
}

inline string Translate(Lang lang, const string &s) {
  if (lang == Lang::Es) return s;
  for (size_t i = 0; i < kTextEntryCount; ++i)
    if (s == kTextEntries[i].es) return TextFor(lang, kTextEntries[i]);
  for (size_t i = 0; i < kTextEntryCount; ++i) {
    const string key = kTextEntries[i].es;
    if (!key.empty() && key.back() == ' ' && s.compare(0, key.size(), key) == 0)
      return string(TextFor(lang, kTextEntries[i])) + s.substr(key.size());
  }
  return s;
}

// Static-pointer lookup for the custom controls submenu.
inline int TranslateCStrIndex(const char *es) {
  if (!es) return -1;
  for (size_t i = 0; i < kTextEntryCount; ++i)
    if (strcmp(kTextEntries[i].es, es) == 0) return (int)i;
  return -1;
}
inline const char *TranslateCStr(Lang lang, const char *es) {
  const int i = TranslateCStrIndex(es);
  if (i < 0) return es;
  return TextFor(lang, kTextEntries[i]);
}

inline bool UiLanguageAvailable(Lang lang) {
  if (lang == Lang::Es || lang == Lang::En) return true;
  return lang == Lang::Ru && kRussianReady;
}

inline const std::vector<Lang> &AvailableUiLanguages() {
  static std::vector<Lang> list = []() {
    std::vector<Lang> v;
    if (UiLanguageAvailable(Lang::Es)) v.push_back(Lang::Es);
    if (UiLanguageAvailable(Lang::En)) v.push_back(Lang::En);
    if (UiLanguageAvailable(Lang::Ru)) v.push_back(Lang::Ru);
    return v;
  }();
  return list;
}

inline const char *UiLanguageLabel(Lang lang) {
  return lang == Lang::En ? "English" : lang == Lang::Ru ? "Russian" : "Espanol";
}

} // namespace locale
} // namespace m3

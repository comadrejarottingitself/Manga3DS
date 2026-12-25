#!/usr/bin/env python3
"""Complete the Russian column of include/manga_translations.h for R08B.
Reads existing entries, applies the Russian text, appends the extra visible and
controls strings, and sets kRussianReady=true. Fails if any old entry is missing.
"""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent.parent
P = ROOT / "include" / "manga_translations.h"

RU = {
"Inicio":"Главная","Buscar":"Поиск","Historial":"История","Ajustes":"Опции",
"Buscar manga...":"Поиск манги...","Buscar manga":"Поиск манги",
"Seguir leyendo":"Продолжить чтение","Guardados":"Сохранённые","Explorar":"Обзор",
"Novedades / MangaPill":"Новинки / MangaPill","Novedades / MangaKatana":"Новинки / MangaKatana",
"Fuente   /   ":"Источник   /   ","Abrir guardados":"Открыть сохранённые",
"Comprobar fuentes":"Проверить источники","Logs de prueba   /   ":"Логи отладки   /   ",
"Salir de Manga3DS":"Выход из Manga3DS","Resultados":"Результаты","Descargas":"Загрузки",
"X  Buscar manga":"X  Поиск манги","Sin capitulos":"Глав нет",
"Pulsa X para buscar una serie":"Нажмите X для поиска серии",
"A Cambiar   B Inicio   START Salir":"A Изменить   B Главная   START Выход",
"Y Eliminar   A Abrir   L/R Pestanas":"Y Удалить   A Открыть   L/R Вкладки",
"A Continuar   Y Capitulos   B Atras":"A Продолжить   Y Главы   B Назад",
"L/R Pestanas   X Buscar   A Abrir   B Atras":"L/R Вкладки   X Поиск   A Открыть   B Назад",
"B  Cancelar":"B  Отмена","A  Elegir    B  Atras":"A  Выбрать    B  Назад",
"A / B  Volver":"A / B  Назад","Volver":"Назад",
"A Seleccionar / B Volver":"A Выбрать / B Назад","A  Seleccionar":"A  Выбрать",
"Eliminar descarga":"Удалить загрузку","Eliminar capitulo":"Удалить главу",
"Eliminar serie":"Удалить серию","Cancelar":"Отмена","Confirmar":"Подтвердить",
"Eliminar":"Удалить","Capitulos":"Главы","Buscando capitulos":"Поиск глав",
"Buscando":"Поиск","Abriendo":"Открытие","Descargando":"Загрузка","Guardada":"Сохранено",
"+ Guardar":"+ Сохранить","A  Leer     Y  Descargar":"A  Читать     Y  Скачать",
"L/R 30   X Guardar serie   START Salir":"L/R 30   X Сохранить серию   START Выход",
"En la consola":"На устройстве","No se pudo guardar el historial.":"Не удалось сохранить историю.",
"No se pudo iniciar la red.":"Не удалось запустить сеть.",
"Tiempo agotado al abrir el capitulo.":"Время ожидания главы истекло.",
"Sin resultados en ":"Нет результатов в ",
"No hay paginas compatibles. Prueba otra fuente.":"Нет подходящих страниц. Попробуйте другой источник.",
"No hay paginas compatibles.":"Нет подходящих страниц.",
"Error al crear el CBZ en la SD.":"Не удалось создать CBZ на SD.",
"Capitulo mayor de 512 MiB.":"Глава больше 512 МиБ.",
"No se pudo crear la pagina.":"Не удалось создать страницу.",
"Error de escritura. Comprueba la SD.":"Ошибка записи. Проверьте SD-карту.",
"No se pudo cerrar el archivo.":"Не удалось закрыть файл.",
"Error al guardar el capitulo.":"Не удалось сохранить главу.",
"No se pudo guardar el marcador.":"Не удалось сохранить закладку.",
"Serie guardada":"Серия сохранена","Serie retirada":"Серия удалена",
"Error al guardar":"Ошибка сохранения","Paginacion distinta":"Другое число страниц",
"Abrir desde la primera pagina":"Открыть с первой страницы",
"A  Abrir    B  Cancelar":"A  Открыть    B  Отмена",
"Otra fuente / Capitulo ":"Другой источник / Глава ",
"No se pudo reanudar. Usa Y para ver capitulos.":"Не удалось продолжить. Нажмите Y для глав.",
"Paginacion distinta. Usa Y para ver capitulos.":"Число страниц другое. Нажмите Y для глав.",
"No se pudo guardar la pagina.":"Не удалось сохранить страницу.",
"No se pudo guardar el capitulo.":"Не удалось сохранить главу.",
"No se pudo abrir el CBZ. Codigo ":"Не удалось открыть CBZ. Код ",
"Sin capitulos disponibles.":"Нет доступных глав.",
"Error al actualizar historial.":"Ошибка обновления истории.",
"Algunos archivos no se pudieron eliminar.":"Некоторые файлы не удалось удалить.",
"Error de escritura":"Ошибка записи",
"Pulsa X en Capitulos para guardar una serie.":"Нажмите X в Главах, чтобы сохранить серию.",
"Falta el archivo en la SD.":"Файл отсутствует на SD.",
"Falta el indice de esta serie.":"Индекс серии отсутствует.",
"No se pudo identificar el capitulo.":"Не удалось определить главу.",
"Fin de los capitulos disponibles":"Конец доступных глав",
"Primer capitulo":"Первая глава","No se pudo abrir el capitulo.":"Не удалось открыть главу.",
"Cambiando fuente":"Смена источника","Estado de fuentes":"Состояние источников",
"Lenta":"Медленно","Disponible":"Доступно","Fallo en ":"Ошибка: ",
"Prueba desde esta consola":"Проверка с этого устройства",
"Busqueda, ficha, capitulo e imagen":"Поиск, серия, глава и изображение",
"Si fallan ambas, revisa el Wi-Fi.":"Если оба недоступны, проверьте Wi-Fi.",
"A  Repetir       B  Volver":"A  Повторить       B  Назад",
"Busqueda":"Поиск","Ficha":"Серия","Imagen":"Изображение","Pendiente":"Ожидание",
"Automático español":"Исп. авто","Automático inglés":"Англ. авто",
"Todas las fuentes":"Все источники","LeerCapitulo":"LeerCapitulo","InManga":"InManga",
"Conexion, busqueda, ficha, capitulos e imagen":"Сеть, поиск, серия, главы и изображение",
"Si fallan las fuentes, revisa el Wi-Fi.":"Если источники недоступны, проверьте Wi-Fi.",
"Logs: r07_http.log":"Логи: r07_http.log","No disponible":"Недоступно",
"Error TLS":"Ошибка TLS","Error HTTP":"Ошибка HTTP","Error de formato":"Ошибка формата",
"Error de imagen":"Ошибка изображения","Lectura / ":"Чтение / ","Calidad / ":"Качество / ",
"Nitidez / ":"Резкость / ","Suave":"Мягкая","Alta":"Сильная","En linea / ":"Онлайн / ",
" / Ultima ":" / Посл. ","Libro":"Книга",
"SS: supermuestreo. HD: 800 x 240.":"SS: суперсэмплинг. HD: 800 x 240.",
"Eco usa CPU":"Eco использует CPU",
"Usa Auto en una consola detectada":"Используйте Авто на определённом устройстве",
"Automatica":"Авто",
}

NEW = [
("Idioma / Language","Idioma / Language","Язык интерфейса"),
("Idioma del contenido / Content language","Idioma del contenido / Content language","Язык контента"),
("Fuente / Source","Fuente / Source","Источник"),
("Espanol  (LeerCapitulo, InManga)","Espanol  (LeerCapitulo, InManga)","Испанский  (LeerCapitulo, InManga)"),
("English  (MangaKatana, MangaPill)","English  (MangaKatana, MangaPill)","Английский  (MangaKatana, MangaPill)"),
("Espanol","Espanol","Испанский"),("English","English","Английский"),("Russian","Russian","Русский"),
("Horizontal","Horizontal","Горизонтально"),("Tiempo agotado","Timed out","Время истекло"),
("No se pudieron cargar los capitulos.","Could not load chapters.","Не удалось загрузить главы."),
("Controles","Controls","Управление"),
("Pagina siguiente","Next page","Следующая страница"),
("Pagina anterior","Previous page","Предыдущая страница"),
("Desplazar adelante","Scroll forward","Прокрутить вперёд"),
("Desplazar atras","Scroll back","Прокрутить назад"),
("Zoom +","Zoom +","Масштаб +"),("Zoom -","Zoom -","Масштаб -"),
("Modo de lectura","Reading mode","Режим чтения"),
("Menu del lector","Reader menu","Меню чтения"),
("Capitulo siguiente","Next chapter","Следующая глава"),
("Capitulo anterior","Previous chapter","Предыдущая глава"),
("Salir del lector","Exit reader","Выйти из чтения"),
("Cruceta arriba","D-pad up","Крестовина вверх"),
("Cruceta abajo","D-pad down","Крестовина вниз"),
("Cruceta izq.","D-pad left","Крестовина влево"),
("Cruceta der.","D-pad right","Крестовина вправо"),
("Circle Pad arriba","Circle Pad up","Circle Pad вверх"),
("Circle Pad abajo","Circle Pad down","Circle Pad вниз"),
("Circle Pad izq.","Circle Pad left","Circle Pad влево"),
("Circle Pad der.","Circle Pad right","Circle Pad вправо"),
("C-Stick arriba","C-Stick up","C-Stick вверх"),
("C-Stick abajo","C-Stick down","C-Stick вниз"),
("C-Stick izq.","C-Stick left","C-Stick влево"),
("C-Stick der.","C-Stick right","C-Stick вправо"),
("(predeterminado)","(default)","(по умолчанию)"),
("Pulsa tecla...","Press a key...","Нажмите клавишу..."),
("Conflicto: ","Conflict: ","Конфликт: "),
(" usado por "," used by "," занято: "),
("A: intercambiar   B/SELECT/START: cancelar","A: swap   B/SELECT/START: cancel","A: обменять   B/SELECT/START: отмена"),
("Pulsa una tecla para la acción","Press one key for the selected action","Нажмите клавишу для действия"),
("Pulsa una tecla para asignarla","Press a key to assign it","Нажмите клавишу для назначения"),
("A: asignar   X: predeterminado   START: volver","A: assign   X: defaults   START: back","A: назначить   X: сброс   START: назад"),
]


def unesc(x):
    return x.replace('\\"', '"').replace('\\\\', '\\')


def esc(x):
    return x.replace("\\", "\\\\").replace('"', '\\"')


def main():
    s = P.read_text()
    entries = []
    for m in re.finditer(r'  \{"((?:[^"\\]|\\.)*)", "((?:[^"\\]|\\.)*)", (nullptr|"(?:[^"\\]|\\.)*")\},', s):
        entries.append([unesc(m.group(1)), unesc(m.group(2)), None])
    assert len(entries) == 121, len(entries)
    missing = [e[0] for e in entries if e[0] not in RU]
    if missing:
        raise SystemExit("missing Russian: " + repr(missing))
    for e in entries:
        e[2] = RU[e[0]]
    seen = {e[0] for e in entries}
    for row in NEW:
        if row[0] in seen:
            raise SystemExit("duplicate key: " + row[0])
        seen.add(row[0])
        entries.append(list(row))
    out = [
        "// Central translation table (R08A/R08B). UI strings only; never URLs, storage keys or provider titles.",
        "// Columns: Spanish (key), English, Russian. Russian is complete since R08B (Jo/jo included).",
        "// Spanish keys stay ASCII; Russian uses UTF-8 Cyrillic rendered by manga_type.h.",
        "#pragma once",
        '#include "manga_locale.h"',
        "#include <string>",
        "#include <vector>",
        "",
        "namespace m3 {",
        "namespace locale {",
        "",
        "struct TextEntry { const char *es; const char *en; const char *ru; };",
        "",
        "static const bool kRussianReady = true;",
        "",
        "static const TextEntry kTextEntries[] = {",
    ]
    for es, en, ru in entries:
        out.append('  {"%s", "%s", "%s"},' % (esc(es), esc(en), esc(ru)))
    out += [
        "};",
        "static const size_t kTextEntryCount = sizeof(kTextEntries) / sizeof(kTextEntries[0]);",
        "",
        "inline const TextEntry *Entries(size_t &count) { count = kTextEntryCount; return kTextEntries; }",
        "",
        "inline const char *TextFor(Lang lang, const TextEntry &e) {",
        "  if (lang == Lang::Ru) return (e.ru && e.ru[0]) ? e.ru : e.en;",
        "  if (lang == Lang::En) return e.en;",
        "  return e.es;",
        "}",
        "",
        "inline string Translate(Lang lang, const string &s) {",
        "  if (lang == Lang::Es) return s;",
        "  for (size_t i = 0; i < kTextEntryCount; ++i)",
        "    if (s == kTextEntries[i].es) return TextFor(lang, kTextEntries[i]);",
        "  for (size_t i = 0; i < kTextEntryCount; ++i) {",
        "    const string key = kTextEntries[i].es;",
        "    if (!key.empty() && key.back() == ' ' && s.compare(0, key.size(), key) == 0)",
        "      return string(TextFor(lang, kTextEntries[i])) + s.substr(key.size());",
        "  }",
        "  return s;",
        "}",
        "",
        "// Static-pointer lookup for the custom controls submenu.",
        "inline int TranslateCStrIndex(const char *es) {",
        "  if (!es) return -1;",
        "  for (size_t i = 0; i < kTextEntryCount; ++i)",
        "    if (strcmp(kTextEntries[i].es, es) == 0) return (int)i;",
        "  return -1;",
        "}",
        "inline const char *TranslateCStr(Lang lang, const char *es) {",
        "  const int i = TranslateCStrIndex(es);",
        "  if (i < 0) return es;",
        "  return TextFor(lang, kTextEntries[i]);",
        "}",
        "",
        "inline bool UiLanguageAvailable(Lang lang) {",
        "  if (lang == Lang::Es || lang == Lang::En) return true;",
        "  return lang == Lang::Ru && kRussianReady;",
        "}",
        "",
        "inline const std::vector<Lang> &AvailableUiLanguages() {",
        "  static std::vector<Lang> list = []() {",
        "    std::vector<Lang> v;",
        "    if (UiLanguageAvailable(Lang::Es)) v.push_back(Lang::Es);",
        "    if (UiLanguageAvailable(Lang::En)) v.push_back(Lang::En);",
        "    if (UiLanguageAvailable(Lang::Ru)) v.push_back(Lang::Ru);",
        "    return v;",
        "  }();",
        "  return list;",
        "}",
        "",
        "inline const char *UiLanguageLabel(Lang lang) {",
        '  return lang == Lang::En ? "English" : lang == Lang::Ru ? "Russian" : "Espanol";',
        "}",
        "",
        "} // namespace locale",
        "} // namespace m3",
        "",
    ]
    P.write_text("\n".join(out))
    print("entries", len(entries))


if __name__ == "__main__":
    main()

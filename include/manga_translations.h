// Central translation table (R08A/R08B). UI strings only; never URLs, storage keys or provider titles.
// Columns: Spanish (key), English, Russian, French, Brazilian Portuguese, Italian. Russian is complete since R08B (Jo/jo included).
// Spanish keys stay ASCII; Russian uses UTF-8 Cyrillic rendered by manga_type.h.
#pragma once
#include "manga_locale.h"
#include <cstring>
#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace m3 {
namespace locale {

struct TextEntry { const char *es; const char *en; const char *ru; const char *fr; const char *pt; const char *it; };

static const bool kRussianReady = true;

static const TextEntry kTextEntries[] = {
  {"Memoria insuficiente","Not enough memory","Недостаточно памяти","Mémoire insuffisante","Memória insuficiente","Memoria insufficiente"},
  {"Memoria insuficiente para abrir el archivo","Not enough memory to open file","Недостаточно памяти для открытия файла","Mémoire insuffisante pour ouvrir le fichier","Memória insuficiente para abrir o arquivo","Memoria insufficiente per aprire il file"},
  {"X Exportar informe","X Export report","X Экспорт отчёта","X Exporter le rapport","X Exportar relatório","X Esporta rapporto"},
  {"Informe de sesion","Session report","Отчёт о сеансе","Rapport de session","Relatório de sessão","Rapporto sessione"},
  {"Informe guardado en la SD","Report saved to SD","Отчёт сохранён на SD","Rapport enregistré sur SD","Relatório salvo no SD","Rapporto salvato su SD"},
  {"No comprobada","Not tested","Не проверено","Non testé","Não testada","Non verificata"},

  {"Cola danada","Damaged queue","Повреждённая очередь","File endommagée","Fila danificada","Coda danneggiata"},
  {"Recuperar copia","Recover backup","Восстановить копию","Restaurer la copie","Recuperar cópia","Ripristina copia"},
  {"Se conservara el archivo danado","Damaged file will be kept","Повреждённый файл сохранится","Le fichier endommagé sera conservé","O arquivo danificado será mantido","Il file danneggiato sarà conservato"},
  {"No se pudo recuperar la cola.","Could not recover queue.","Не удалось восстановить очередь.","Impossible de restaurer la file.","Não foi possível recuperar a fila.","Impossibile recuperare la coda."},
  {"No se pudo leer la cola. Comprueba la SD.","Could not read queue. Check SD card.","Не удалось прочитать очередь. Проверьте SD.","Impossible de lire la file. Vérifiez la SD.","Não foi possível ler a fila. Verifique a SD.","Impossibile leggere la coda. Controlla la SD."},
  {"No se pudo guardar la cola. Comprueba la SD.","Could not save queue. Check SD card.","Не удалось сохранить очередь. Проверьте SD.","Impossible de sauvegarder la file. Vérifiez la SD.","Não foi possível salvar a fila. Verifique a SD.","Impossibile salvare la coda. Controlla la SD."},

  {"Total","Total","Всего","Total","Total","Totale"},
  {"Estadisticas","Statistics","Статистика","Statistiques","Estatísticas","Statistiche"},
  {"A Ver estadisticas","A View statistics","A Статистика","A Voir les statistiques","A Ver estatísticas","A Vedi statistiche"},
  {"Datos guardados en la consola","Data stored on console","Данные на консоли","Données sur la console","Dados salvos no console","Dati sulla console"},
  {"Tiempo de lectura","Reading time","Время чтения","Temps de lecture","Tempo de leitura","Tempo di lettura"},
  {"Paginas leidas","Pages read","Прочитано страниц","Pages lues","Páginas lidas","Pagine lette"},
  {"Sesiones","Sessions","Сеансы","Sessions","Sessões","Sessioni"},
  {"Archivos completados","Files completed","Файлы завершены","Fichiers terminés","Arquivos concluídos","File completati"},
  {"Ultimos 7 dias","Last 7 days","Последние 7 дней","7 derniers jours","Últimos 7 dias","Ultimi 7 giorni"},
  {"Racha actual","Current streak","Текущая серия","Série actuelle","Sequência atual","Serie attuale"},
  {"Mejor racha","Best streak","Лучшая серия","Meilleure série","Melhor sequência","Serie migliore"},
  {"Hoy","Today","Сегодня","Auj.","Hoje","Oggi"},
  {"dias","days","дни","jours","dias","giorni"},
  {"Abrir","Open","Открыть","Ouvrir","Abrir","Apri"},
  {"Estado","Status","Статус","État","Estado","Stato"},
  {"Pagina","Page","Страница","Page","Página","Pagina"},
  {"Colecciones","Collections","Коллекции","Collections","Coleções","Collezioni"},
  {"A Abrir colecciones","A Open collections","A Коллекции","A Ouvrir les collections","A Abrir coleções","A Apri collezioni"},
  {"Tus listas de manga","Your manga lists","Ваши списки манги","Vos listes de mangas","Suas listas de mangá","Le tue liste manga"},
  {"Nueva coleccion","New collection","Новая коллекция","Nouvelle collection","Nova coleção","Nuova collezione"},
  {"Cambiar nombre","Rename","Переименовать","Renommer","Renomear","Rinomina"},
  {"Eliminar coleccion","Delete collection","Удалить коллекцию","Supprimer la collection","Excluir coleção","Elimina collezione"},

  {"Leyendo","Reading","Читаю","En lecture","Lendo","In lettura"},
  {"Por leer","Planned","Запланировано","À lire","Para ler","Da leggere"},
  {"Terminado","Finished","Завершено","Terminé","Concluído","Completato"},
  {"Automatico","Automatic","Автоматически","Automatique","Automático","Automatico"},
  {"Ajuste global","Global setting","Общая настройка","Réglage global","Configuração global","Impostazione globale"},
  {"HUD de lectura","Reader HUD","Панель чтения","Interface de lecture","HUD de leitura","HUD di lettura"},
  {"Oculto","Hidden","Скрыта","Masquée","Oculto","Nascosto"},
  {"Visible","Visible","Видима","Visible","Visível","Visibile"},
  {"Zoom inicial","Initial zoom","Начальный масштаб","Zoom initial","Zoom inicial","Zoom iniziale"},
  {"Sentido de lectura","Reading direction","Направление чтения","Sens de lecture","Sentido de leitura","Direzione di lettura"},
  {"Derecha a izquierda","Right to left","Справа налево","Droite à gauche","Direita para esquerda","Da destra a sinistra"},
  {"Izquierda a derecha","Left to right","Слева направо","Gauche à droite","Esquerda para direita","Da sinistra a destra"},
  {"Opciones del manga","Manga options","Настройки манги","Options du manga","Opções do mangá","Opzioni manga"},

  {"Explorar catalogo","Explore catalog","Каталог","Explorer le catalogue","Explorar catálogo","Esplora catalogo"},
  {"A Explorar catalogo","A Explore catalog","A Каталог","A Explorer le catalogue","A Explorar catálogo","A Esplora catalogo"},
  {"Generos y filtros","Genres and filters","Жанры и фильтры","Genres et filtres","Gêneros e filtros","Generi e filtri"},
  {"Generos","Genres","Жанры","Genres","Gêneros","Generi"},
  {"Temas","Themes","Темы","Thèmes","Temas","Temi"},
  {"Demografia","Demographics","Аудитория","Public","Demografia","Pubblico"},
  {"Formatos","Formats","Форматы","Formats","Formatos","Formati"},
  {"Publicacion","Publication","Публикация","Publication","Publicação","Pubblicazione"},
  {"Pagina anterior","Previous page","Предыдущая страница","Page précédente","Página anterior","Pagina precedente"},
  {"Pagina siguiente","Next page","Следующая страница","Page suivante","Próxima página","Pagina successiva"},
  {"Cambiar filtro","Change filter","Изменить фильтр","Changer le filtre","Alterar filtro","Cambia filtro"},
  {"Y Paginas   X Buscar   A Abrir","Y Pages   X Search   A Open","Y Страницы   X Поиск   A Открыть","Y Pages   X Chercher   A Ouvrir","Y Páginas   X Buscar   A Abrir","Y Pagine   X Cerca   A Apri"},

  {"Inicio", "Home", "Главная", "Accueil", "Início", "Home"},
  {"Buscar", "Search", "Поиск", "Recherche", "Buscar", "Cerca"},
  {"Historial", "History", "История", "Historique", "Histórico", "Cronologia"},
  {"Ajustes", "Settings", "Опции", "Paramètres", "Configurações", "Impostazioni"},
  {"Lectura", "Reading", "Чтение", "Lecture", "Leitura", "Lettura"},
  {"Interfaz", "Interface", "Интерфейс", "Interface", "Interface", "Interfaccia"},
  {"Contenido", "Content", "Контент", "Contenu", "Conteúdo", "Contenuti"},
  {"Sistema", "System", "Система", "Système", "Sistema", "Sistema"},
  {"Buscar actualizaciones","Check updates","Проверить обновления","Rechercher mises à jour","Buscar atualizações","Cerca aggiornamenti"},
  {"Comprobando actualizacion","Checking for update","Проверка обновлений","Recherche de mise à jour","Verificando atualização","Ricerca aggiornamento"},
  {"Ya tienes la ultima version","Already up to date","Установлена последняя версия","Version à jour","Já está atualizado","Versione aggiornata"},
  {"Error de red al actualizar","Update network error","Ошибка сети обновления","Erreur réseau de mise à jour","Erro de rede na atualização","Errore rete aggiornamento"},
  {"Actualizacion no verificada","Update could not be verified","Обновление не проверено","Mise à jour non vérifiée","Atualização não verificada","Aggiornamento non verificato"},
  {"Error al guardar actualizacion","Could not save update","Ошибка сохранения обновления","Erreur d'enregistrement","Erro ao salvar atualização","Errore salvataggio aggiornamento"},
  {"El archivo de actualizacion ya existe","Update file already exists","Файл обновления уже есть","Fichier de mise à jour existant","Arquivo já existe","File aggiornamento già esistente"},
  {"Descargar CIA (FBI)","Download CIA (FBI)","Скачать CIA (FBI)","Télécharger CIA (FBI)","Baixar CIA (FBI)","Scarica CIA (FBI)"},
  {"Descargar 3DSX (manual)","Download 3DSX (manual)","Скачать 3DSX (вручную)","Télécharger 3DSX (manuel)","Baixar 3DSX (manual)","Scarica 3DSX (manuale)"},
  {"Actualizacion disponible","Update available","Доступно обновление","Mise à jour disponible","Atualização disponível","Aggiornamento disponibile"},
  {"Confirmar descarga","Confirm download","Подтвердить загрузку","Confirmer téléchargement","Confirmar download","Conferma download"},
  {"Descargar","Download","Скачать","Télécharger","Baixar","Scarica"},
  {"Preparando actualizacion","Preparing update","Подготовка обновления","Préparation mise à jour","Preparando atualização","Preparazione aggiornamento"},
  {"Actualizacion verificada","Update verified","Обновление проверено","Mise à jour vérifiée","Atualização verificada","Aggiornamento verificato"},
  {"Instala el CIA con FBI desde /cias","Install the CIA with FBI from /cias","Установите CIA через FBI из /cias","Installez le CIA avec FBI depuis /cias","Instale o CIA pelo FBI em /cias","Installa il CIA con FBI da /cias"},
  {"3DSX en /manga3ds-updates. Sustituye con la app cerrada","3DSX in /manga3ds-updates. Replace with app closed","3DSX в /manga3ds-updates. Замените с закрытым приложением","3DSX dans /manga3ds-updates. Remplacez après fermeture","3DSX em /manga3ds-updates. Substitua com o app fechado","3DSX in /manga3ds-updates. Sostituisci a app chiusa"},

  {"A Abrir   B Inicio   START Salir", "A Open   B Home   START Exit", "A Открыть   B Главная   START Выход", "A Ouvrir B Accueil START Quitter", "A Abrir B Início START Sair", "A Apri B Home START Esci"},
  {"A Cambiar   B Volver", "A Change   B Back", "A Изменить   B Назад", "A Modifier B Retour", "A Alterar B Voltar", "A Cambia B Indietro"},
  {"Buscar manga...", "Search manga...", "Поиск манги...", "Chercher un manga...", "Buscar mangá...", "Cerca manga..."},
  {"Buscar manga", "Search manga", "Поиск манги", "Chercher un manga", "Buscar mangá", "Cerca manga"},
  {"Seguir leyendo", "Continue reading", "Продолжить чтение", "Continuer la lecture", "Continuar lendo", "Continua a leggere"},
  {"Guardados", "Saved", "Сохранённые", "Enregistrés", "Salvos", "Salvati"},
  {"Favoritos","Favorites","Избранное", "Favoris", "Favoritos", "Preferiti"},
  {"Repetir tutorial","Replay tutorial","Повторить обучение", "Revoir le tutoriel", "Rever tutorial", "Ripeti tutorial"},
  {"Licencias de terceros","Third Party Licenses","Сторонние лицензии", "Licences tierces", "Licenças de terceiros", "Licenze di terze parti"},
  {"Licencias","Licenses","Лицензии", "Licences", "Licenças", "Licenze"},
  {"B Indice","B Index","B Список", "B Index", "B Índice", "B Indice"},
  {"Copyright y licencias","Copyright and licenses","Авторские права и лицензии", "Droits et licences", "Direitos e licenças", "Copyright e licenze"},
  {"Autores y atribucion","Authors and attribution","Авторы и атрибуция", "Auteurs et attribution", "Autores e créditos", "Autori e attribuzioni"},
  {"Avisos de terceros","Third-party notices","Уведомления третьих сторон", "Avis de tiers", "Avisos de terceiros", "Avvisi di terze parti"},
  {"Licencia del proyecto","Project license","Лицензия проекта", "Licence du projet", "Licença do projeto", "Licenza del progetto"},
  {"Codigo fuente correspondiente","Corresponding source","Соответствующий исходный код", "Code source correspondant", "Código-fonte correspondente", "Codice sorgente corrispondente"},
  {"Documento no disponible. Consulta el paquete de codigo fuente.","Document unavailable. See the corresponding source package.","Документ недоступен. См. пакет исходного кода.", "Document indisponible. Voir le code source.", "Documento indisponível. Consulte o código-fonte.", "Documento non disponibile. Consulta il pacchetto del codice sorgente."},
  {"L Anterior","L Previous","L Назад", "L Précédent", "L Anterior", "L Prec."},
  {"B Volver","B Back","B Назад", "B Retour", "B Voltar", "B Indietro"},
  {"A Siguiente","A Next","A Далее", "A Suivant", "A Próximo", "A Avanti"},
  {"Y Eliminar","Y Delete","Y Удалить", "Y Supprimer", "Y Excluir", "Y Elimina"},
  {"A Cambiar","A Change","A Изменить", "A Modifier", "A Alterar", "A Cambia"},
  {"A Continuar","A Continue","A Продолжить", "A Continuer", "A Continuar", "A Continua"},
  {"A Abrir","A Open","A Открыть", "A Ouvrir", "A Abrir", "A Apri"},
  {"A Leer","A Read","A Читать", "A Lire", "A Ler", "A Leggi"},
  {"A  Leer","A Read","A Читать", "A Lire", "A Ler", "A Leggi"},
  {"Y Descargar","Y Download","Y Загрузить", "Y Télécharger", "Y Baixar", "Y Scarica"},
  {"Descarga completada","Download complete","Загрузка завершена", "Téléchargement terminé", "Download concluído", "Download completato"},
  {"X Buscar manga","X Search manga","X Поиск манги", "X Chercher un manga", "X Buscar mangá", "X Cerca manga"},
  {"Explorar", "Explore", "Обзор", "Explorer", "Explorar", "Esplora"},
  {"Novedades / MangaPill", "Latest / MangaPill", "Новинки / MangaPill", "Nouveautés / MangaPill", "Novidades / MangaPill", "Novità / MangaPill"},
  {"Novedades / MangaKatana", "Latest / MangaKatana", "Новинки / MangaKatana", "Nouveautés / MangaKatana", "Novidades / MangaKatana", "Novità / MangaKatana"},
  {"Fuente   /   ", "Source   /   ", "Источник   /   ", "Source   /   ", "Fonte   /   ", "Fonte   /   "},
  {"Abrir guardados", "Open saved", "Открыть сохранённые", "Ouvrir les favoris", "Abrir salvos", "Apri salvati"},
  {"Comprobar fuentes", "Check sources", "Проверить источники", "Vérifier les sources", "Verificar fontes", "Verifica fonti"},
  {"Logs de prueba   /   ", "Debug logs   /   ", "Логи отладки   /   ", "Journaux   /   ", "Logs   /   ", "Log di prova   /   "},
  {"Salir de Manga3DS", "Exit Manga3DS", "Выход из Manga3DS", "Quitter Manga3DS", "Sair do Manga3DS", "Esci da Manga3DS"},
  {"Salir de Manga3DS?", "Exit Manga3DS?", "Выйти из Manga3DS?", "Quitter Manga3DS ?", "Sair do Manga3DS?", "Uscire da Manga3DS?"},
  {"Salir", "Exit", "Выход", "Quitter", "Sair", "Esci"},
  {"Tema", "Theme", "Тема", "Thème", "Tema", "Tema"},
  {"Carmesí", "Carmine", "Кармин", "Carmin", "Carmim", "Carminio"},
  {"Azul", "Blue", "Синий", "Bleu", "Azul", "Blu"},
  {"Violeta", "Violet", "Фиолетовый", "Violet", "Violeta", "Viola"},
  {"Verde", "Green", "Зелёный", "Vert", "Verde", "Verde"},
  {"Ámbar", "Amber", "Янтарный", "Ambre", "Âmbar", "Ambra"},
  {"Animaciones", "Animations", "Анимации", "Animations", "Animações", "Animazioni"},
  {"Completas", "Full", "Полные", "Complètes", "Completas", "Complete"},
  {"Reducidas", "Reduced", "Упрощённые", "Réduites", "Reduzidas", "Ridotte"},
  {"Desactivadas", "Off", "Выкл.", "Désactivées", "Desativadas", "Disattivate"},
  {"Resultados", "Results", "Результаты", "Résultats", "Resultados", "Risultati"},
  {"Descargas", "Downloads", "Загрузки", "Téléchargements", "Downloads", "Download"},
  {"X  Buscar manga", "X  Search manga", "X  Поиск манги", "X Chercher un manga", "X Buscar mangá", "X Cerca manga"},
  {"Sin capitulos", "No chapters", "Глав нет", "Aucun chapitre", "Sem capítulos", "Nessun capitolo"},
  {"Pulsa X para buscar una serie", "Press X to search for a series", "Нажмите X для поиска серии", "Appuie sur X pour chercher une série", "Aperte X para buscar uma série", "Premi X per cercare una serie"},
  {"A Cambiar   B Inicio   START Salir", "A Change   B Home   START Exit", "A Изменить   B Главная   START Выход", "A Modifier B Accueil START Quitter", "A Alterar B Início START Sair", "A Cambia   B Home   START Esci"},
  {"Y Eliminar   A Abrir   L/R Pestanas", "Y Delete   A Open   L/R Tabs", "Y Удалить   A Открыть   L/R Вкладки", "Y Supprimer A Ouvrir L/R Onglets", "Y Excluir A Abrir L/R Abas", "Y Elimina   A Apri   L/R Schede"},
  {"A Continuar   Y Capitulos   B Atras", "A Resume   Y Chapters   B Back", "A Продолжить   Y Главы   B Назад", "A Reprendre Y Chapitres B Retour", "A Continuar Y Capítulos B Voltar", "A Continua   Y Capitoli   B Indietro"},
  {"L/R Pestanas   X Buscar   A Abrir   B Atras", "L/R Tabs   X Search   A Open   B Back", "L/R Вкладки   X Поиск   A Открыть   B Назад", "L/R Onglets X Chercher A Ouvrir B Retour", "L/R Abas X Buscar A Abrir B Voltar", "L/R Schede   X Cerca   A Apri   B Indietro"},
  {"B  Cancelar", "B  Cancel", "B  Отмена", "B Annuler", "B Cancelar", "B Annulla"},
  {"A  Elegir    B  Atras", "A  Select    B  Back", "A  Выбрать    B  Назад", "A Choisir B Retour", "A Escolher B Voltar", "A Seleziona    B Indietro"},
  {"A / B  Volver", "A / B  Back", "A / B  Назад", "A / B Retour", "A / B Voltar", "A / B Indietro"},
  {"Volver", "Back", "Назад", "Retour", "Voltar", "Indietro"},
  {"A Elegir / B Volver", "A Select / B Back", "A Выбрать / B Назад", "A Choisir / B Retour", "A Escolher / B Voltar", "A Seleziona / B Indietro"},
  {"A Seleccionar / B Volver", "A Select / B Back", "A Выбрать / B Назад", "A Choisir / B Retour", "A Escolher / B Voltar", "A Seleziona / B Indietro"},
  {"A  Seleccionar", "A  Select", "A  Выбрать", "A Choisir", "A Selecionar", "A Seleziona"},
  {"Eliminar descarga", "Delete download", "Удалить загрузку", "Supprimer le téléchargement", "Excluir download", "Elimina download"},
  {"Eliminar capitulo", "Delete chapter", "Удалить главу", "Supprimer le chapitre", "Excluir capítulo", "Elimina capitolo"},
  {"Eliminar serie", "Delete series", "Удалить серию", "Supprimer la série", "Excluir série", "Elimina serie"},
  {"Cancelar", "Cancel", "Отмена", "Annuler", "Cancelar", "Annulla"},
  {"Confirmar", "Confirm", "Подтвердить", "Confirmer", "Confirmar", "Conferma"},
  {"Eliminar", "Delete", "Удалить", "Supprimer", "Excluir", "Elimina"},
  {"Capitulos", "Chapters", "Главы", "Chapitres", "Capítulos", "Capitoli"},
  {"Buscando capitulos", "Finding chapters", "Поиск глав", "Recherche des chapitres", "Buscando capítulos", "Ricerca capitoli"},
  {"Buscando", "Searching", "Поиск", "Recherche", "Buscando", "Ricerca in corso"},
  {"Abriendo", "Opening", "Открытие", "Ouverture", "Abrindo", "Apertura"},
  {"Descargando", "Downloading", "Загрузка", "Téléchargement", "Baixando", "Download in corso"},
  {"Guardada", "Saved", "Сохранено", "Enregistrée", "Salva", "Salvata"},
  {"+ Guardar", "+ Save", "+ Сохранить", "+ Enregistrer", "+ Salvar", "+ Salva"},
  {"A  Leer     Y  Descargar", "A  Read     Y  Download", "A  Читать     Y  Скачать", "A Lire     Y Télécharger", "A Ler     Y Baixar", "A Leggi     Y Scarica"},
  {"L/R 30   X Guardar serie   START Salir", "L/R 30   X Save series   START Exit", "L/R 30   X Сохранить серию   START Выход", "L/R 30 X Favori START Quitter", "L/R 30 X Favorito START Sair", "L/R 30   X Salva serie   START Esci"},
  {"En la consola", "On console", "На устройстве", "Sur la console", "No console", "Sulla console"},
  {"No se pudo guardar el historial.", "Could not save history.", "Не удалось сохранить историю.", "Échec de sauvegarde de l'historique.", "Falha ao salvar histórico.", "Impossibile salvare la cronologia."},
  {"No se pudo iniciar la red.", "Could not start network.", "Не удалось запустить сеть.", "Impossible d'activer le réseau.", "Falha ao iniciar a rede.", "Impossibile avviare la rete."},
  {"Tiempo agotado al abrir el capitulo.", "Chapter open timed out.", "Время ожидания главы истекло.", "Délai dépassé à l'ouverture du chapitre.", "Tempo esgotado ao abrir o capítulo.", "Tempo scaduto durante l'apertura del capitolo."},
  {"Sin resultados en ", "No results on ", "Нет результатов в ", "Aucun résultat sur ", "Sem resultados em ", "Nessun risultato su "},
  {"No hay paginas compatibles. Prueba otra fuente.", "No compatible pages. Try another source.", "Нет подходящих страниц. Попробуйте другой источник.", "Aucune page compatible. Essaie une autre source.", "Sem páginas compatíveis. Tente outra fonte.", "Nessuna pagina compatibile. Prova un'altra fonte."},
  {"No hay paginas compatibles.", "No compatible pages.", "Нет подходящих страниц.", "Aucune page compatible.", "Sem páginas compatíveis.", "Nessuna pagina compatibile."},
  {"Error al crear el CBZ en la SD.", "Could not create CBZ on SD.", "Не удалось создать CBZ на SD.", "Impossible de créer le CBZ sur la SD.", "Não foi possível criar CBZ no SD.", "Impossibile creare il CBZ sulla SD."},
  {"Capitulo mayor de 512 MiB.", "Chapter exceeds 512 MiB.", "Глава больше 512 МиБ.", "Chapitre supérieur à 512 Mio.", "Capítulo acima de 512 MiB.", "Il capitolo supera 512 MiB."},
  {"No se pudo crear la pagina.", "Could not create page.", "Не удалось создать страницу.", "Impossible de créer la page.", "Não foi possível criar a página.", "Impossibile creare la pagina."},
  {"Error de escritura. Comprueba la SD.", "Write error. Check SD card.", "Ошибка записи. Проверьте SD-карту.", "Erreur d'écriture. Vérifie la SD.", "Erro de gravação. Verifique o SD.", "Errore di scrittura. Controlla la SD."},
  {"No se pudo cerrar el archivo.", "Could not close file.", "Не удалось закрыть файл.", "Impossible de fermer le fichier.", "Não foi possível fechar o arquivo.", "Impossibile chiudere il file."},
  {"Error al guardar el capitulo.", "Could not save chapter.", "Не удалось сохранить главу.", "Impossible d'enregistrer le chapitre.", "Não foi possível salvar o capítulo.", "Errore nel salvataggio del capitolo."},
  {"No se pudo guardar el marcador.", "Could not save bookmark.", "Не удалось сохранить закладку.", "Impossible d'enregistrer le signet.", "Não foi possível salvar o marcador.", "Impossibile salvare il segnalibro."},
  {"Serie guardada", "Series saved", "Серия сохранена", "Série enregistrée", "Série salva", "Serie salvata"},
  {"Serie retirada", "Series removed", "Серия удалена", "Série retirée", "Série removida", "Serie rimossa"},
  {"Error al guardar", "Save error", "Ошибка сохранения", "Erreur de sauvegarde", "Erro ao salvar", "Errore di salvataggio"},
  {"Paginacion distinta", "Different pagination", "Другое число страниц", "Pagination différente", "Paginação diferente", "Paginazione diversa"},
  {"Abrir desde la primera pagina", "Open from first page", "Открыть с первой страницы", "Ouvrir à la première page", "Abrir na primeira página", "Apri dalla prima pagina"},
  {"A  Abrir    B  Cancelar", "A  Open    B  Cancel", "A  Открыть    B  Отмена", "A Ouvrir B Annuler", "A Abrir B Cancelar", "A Apri    B Annulla"},
  {"Otra fuente / Capitulo ", "Other source / Chapter ", "Другой источник / Глава ", "Autre source / Chapitre ", "Outra fonte / Capítulo ", "Altra fonte / Capitolo "},
  {"No se pudo reanudar. Usa Y para ver capitulos.", "Could not resume. Press Y for chapters.", "Не удалось продолжить. Нажмите Y для глав.", "Impossible de reprendre. Y : chapitres.", "Não foi possível retomar. Y: capítulos.", "Impossibile riprendere. Premi Y per i capitoli."},
  {"Paginacion distinta. Usa Y para ver capitulos.", "Different pagination. Press Y for chapters.", "Число страниц другое. Нажмите Y для глав.", "Pagination différente. Y : chapitres.", "Paginação diferente. Y: capítulos.", "Paginazione diversa. Premi Y per i capitoli."},
  {"No se pudo guardar la pagina.", "Could not save page.", "Не удалось сохранить страницу.", "Impossible d'enregistrer la page.", "Não foi possível salvar a página.", "Impossibile salvare la pagina."},
  {"No se pudo guardar el capitulo.", "Could not save chapter.", "Не удалось сохранить главу.", "Impossible d'enregistrer le chapitre.", "Não foi possível salvar o capítulo.", "Impossibile salvare il capitolo."},
  {"No se pudo abrir el CBZ. Codigo ", "Could not open CBZ. Code ", "Не удалось открыть CBZ. Код ", "Impossible d'ouvrir le CBZ. Code ", "Não foi possível abrir o CBZ. Código ", "Impossibile aprire il CBZ. Codice "},
  {"Sin capitulos disponibles.", "No chapters available.", "Нет доступных глав.", "Aucun chapitre disponible.", "Nenhum capítulo disponível.", "Nessun capitolo disponibile."},
  {"Error al actualizar historial.", "Could not update history.", "Ошибка обновления истории.", "Impossible d'actualiser l'historique.", "Falha ao atualizar histórico.", "Errore nell'aggiornare la cronologia."},
  {"Tamano no disponible", "Size unavailable", "Размер неизвестен", "Taille indisponible", "Tamanho indisponível", "Dimensione non disponibile"},
  {"Archivos eliminados: ", "Files deleted: ", "Удалено файлов: ", "Fichiers supprimés : ", "Arquivos excluídos: ", "File eliminati: "},
  {"Tamano eliminado: ", "Deleted size: ", "Удалённый объём: ", "Taille supprimée : ", "Tamanho excluído: ", "Spazio liberato: "},
  {"Algunos archivos no se pudieron eliminar.", "Some files could not be deleted.", "Некоторые файлы не удалось удалить.", "Certains fichiers n'ont pas pu être supprimés.", "Alguns arquivos não puderam ser excluídos.", "Impossibile eliminare alcuni file."},
  {"Error de escritura", "Write error", "Ошибка записи", "Erreur d'écriture", "Erro de gravação", "Errore di scrittura"},
  {"Pulsa X en Capitulos para guardar una serie.", "Press X in Chapters to save a series.", "Нажмите X в Главах, чтобы сохранить серию.", "Appuie sur X dans Chapitres pour enregistrer.", "Aperte X em Capítulos para salvar.", "Premi X in Capitoli per salvare una serie."},
  {"Falta el archivo en la SD.", "File missing from SD.", "Файл отсутствует на SD.", "Fichier absent de la SD.", "Arquivo ausente no SD.", "File assente dalla SD."},
  {"Falta el indice de esta serie.", "Series index missing.", "Индекс серии отсутствует.", "Index de la série manquant.", "Índice da série ausente.", "Indice della serie mancante."},
  {"No se pudo identificar el capitulo.", "Could not identify chapter.", "Не удалось определить главу.", "Chapitre non identifié.", "Capítulo não identificado.", "Impossibile identificare il capitolo."},
  {"Fin de los capitulos disponibles", "End of available chapters", "Конец доступных глав", "Fin des chapitres disponibles", "Fim dos capítulos disponíveis", "Fine dei capitoli disponibili"},
  {"Primer capitulo", "First chapter", "Первая глава", "Premier chapitre", "Primeiro capítulo", "Primo capitolo"},
  {"No se pudo abrir el capitulo.", "Could not open chapter.", "Не удалось открыть главу.", "Impossible d'ouvrir le chapitre.", "Não foi possível abrir o capítulo.", "Impossibile aprire il capitolo."},
  {"Cambiando fuente", "Switching source", "Смена источника", "Changement de source", "Trocando fonte", "Cambio fonte in corso"},
  {"Estado de fuentes", "Source status", "Состояние источников", "État des sources", "Estado das fontes", "Stato delle fonti"},
  {"Lenta", "Slow", "Медленно", "Lente", "Lenta", "Lenta"},
  {"Disponible", "Available", "Доступно", "Disponible", "Disponível", "Disponibile"},
  {"Fallo en ", "Failed at ", "Ошибка: ", "Échec : ", "Falha em ", "Errore in "},
  {"Prueba desde esta consola", "Test from this console", "Проверка с этого устройства", "Test sur cette console", "Teste neste console", "Test da questa console"},
  {"Busqueda, ficha, capitulo e imagen", "Search, series, chapter and image", "Поиск, серия, глава и изображение", "Recherche, série, chapitre et image", "Busca, série, capítulo e imagem", "Ricerca, scheda, capitolo e immagine"},
  {"Si fallan ambas, revisa el Wi-Fi.", "If both fail, check Wi-Fi.", "Если оба недоступны, проверьте Wi-Fi.", "Si les deux échouent, vérifie le Wi-Fi.", "Se ambas falharem, verifique o Wi-Fi.", "Se entrambe falliscono, controlla il Wi-Fi."},
  {"A  Repetir       B  Volver", "A  Retry       B  Back", "A  Повторить       B  Назад", "A Réessayer B Retour", "A Repetir B Voltar", "A Riprova       B Indietro"},
  {"Busqueda", "Search", "Поиск", "Recherche", "Busca", "Ricerca"},
  {"Ficha", "Series", "Серия", "Série", "Série", "Scheda"},
  {"Imagen", "Image", "Изображение", "Image", "Imagem", "Immagine"},
  {"Pendiente", "Pending", "Ожидание", "En attente", "Pendente", "In attesa"},
  {"Automático español", "Spanish auto", "Исп. авто", "Espagnol auto", "Espanhol auto", "Spagnolo automatico"},
  {"Automático inglés", "English auto", "Англ. авто", "Anglais auto", "Inglês auto", "Inglese automatico"},
  {"Todas las fuentes", "All sources", "Все источники", "Toutes les sources", "Todas as fontes", "Tutte le fonti"},
  {"LeerCapitulo", "LeerCapitulo", "LeerCapitulo", "LeerCapitulo", "LeerCapitulo", "LeerCapitulo"},
  {"InManga", "InManga", "InManga", "InManga", "InManga", "InManga"},
  {"Conexion, busqueda, ficha, capitulos e imagen", "Connection, search, series, chapters and image", "Сеть, поиск, серия, главы и изображение", "Connexion, recherche, série, chapitres et image", "Conexão, busca, série, capítulos e imagem", "Connessione, ricerca, scheda, capitoli e immagine"},
  {"Si fallan las fuentes, revisa el Wi-Fi.", "If all sources fail, check Wi-Fi.", "Если источники недоступны, проверьте Wi-Fi.", "Si toutes échouent, vérifie le Wi-Fi.", "Se todas falharem, verifique o Wi-Fi.", "Se le fonti falliscono, controlla il Wi-Fi."},
  {"Logs: r07_http.log", "Logs: r07_http.log", "Логи: r07_http.log", "Logs : r07_http.log", "Logs: r07_http.log", "Log: r07_http.log"},
  {"No disponible", "Unavailable", "Недоступно", "Indisponible", "Indisponível", "Non disponibile"},
  {"Error TLS", "TLS error", "Ошибка TLS", "Erreur TLS", "Erro TLS", "Errore TLS"},
  {"No se pudo iniciar la busqueda.","Could not start search.","Не удалось начать поиск.","Recherche impossible.","Não foi possível pesquisar.","Ricerca non avviata."},
  {"Tiempo agotado al buscar.","Search timed out.","Время поиска истекло.","Délai de recherche expiré.","Tempo de busca esgotado.","Ricerca scaduta."},
  {"Fallaron todas las fuentes.","All sources failed.","Все источники недоступны.","Toutes les sources ont échoué.","Todas as fontes falharam.","Tutte le fonti non disponibili."},
  {"Sin resultados en fuentes disponibles.","No results from available sources.","Нет результатов в доступных источниках.","Aucun résultat des sources disponibles.","Sem resultados nas fontes disponíveis.","Nessun risultato dalle fonti disponibili."},
  {"Reloj de la consola","Console clock","Часы консоли","Horloge console","Relógio do console","Orologio console"},
  {"Comprueba fecha y hora.","Check date and time.","Проверьте дату и время.","Vérifiez la date et l'heure.","Confira a data e hora.","Controlla data e ora."},
  {"Comprueba la conexion Wi-Fi.","Check Wi-Fi connection.","Проверьте подключение Wi-Fi.","Vérifiez le Wi-Fi.","Confira a conexão Wi-Fi.","Controlla la rete Wi-Fi."},
  {"Prueba otra fuente.","Try another source.","Попробуйте другой источник.","Essayez une autre source.","Tente outra fonte.","Prova un'altra fonte."},
  {"Exporta el informe para revisar.","Export the report for review.","Экспортируйте отчёт.","Exportez le rapport.","Exporte o relatório.","Esporta il rapporto."},
  {"Error HTTP", "HTTP error", "Ошибка HTTP", "Erreur HTTP", "Erro HTTP", "Errore HTTP"},
  {"Error de formato", "Format error", "Ошибка формата", "Erreur de format", "Erro de formato", "Errore di formato"},
  {"Error de imagen", "Image error", "Ошибка изображения", "Erreur d'image", "Erro de imagem", "Errore immagine"},
  {"Lectura / ", "Reader / ", "Чтение / ", "Lecture / ", "Leitura / ", "Lettura / "},
  {"Calidad / ", "Quality / ", "Качество / ", "Qualité / ", "Qualidade / ", "Qualità / "},
  {"Nitidez / ", "Sharpness / ", "Резкость / ", "Netteté / ", "Nitidez / ", "Nitidezza / "},
  {"Suave", "Soft", "Мягкая", "Douce", "Suave", "Leggera"},
  {"Alta", "Strong", "Сильная", "Forte", "Alta", "Alta"},
  {"En linea / ", "Streaming / ", "Онлайн / ", "En ligne / ", "Online / ", "Streaming / "},
  {" / Ultima ", " / Last ", " / Посл. ", " / Dernier ", " / Último ", " / Ultima "},
  {"Libro", "Book", "Книга", "Livre", "Livro", "Libro"},
  {"SS: supermuestreo. HD: 800 x 240.", "SS: supersampling. HD: 800 x 240.", "SS: суперсэмплинг. HD: 800 x 240.", "SS : suréchantillonnage. HD : 800 x 240.", "SS: superamostragem. HD: 800 x 240.", "SS: supersampling. HD: 800 x 240."},
  {"Eco usa CPU", "Eco uses CPU", "Eco использует CPU", "Eco utilise le CPU", "Eco usa CPU", "Eco usa la CPU"},
  {"Usa Auto en una consola detectada", "Use Auto on a detected system", "Используйте Авто на определённом устройстве", "Auto si la console est reconnue", "Use Auto com console detectado", "Usa Auto su una console rilevata"},
  {"Automatica", "Auto", "Авто", "Auto", "Auto", "Automatica"},
  {"Idioma / Language", "Idioma / Language", "Язык интерфейса", "Langue / Language", "Idioma / Language", "Lingua / Language"},
  {"Idioma de interfaz", "Interface language", "Язык интерфейса", "Langue de l'interface", "Idioma da interface", "Lingua dell'interfaccia"},
  {"Idioma de lectura", "Reading language", "Язык чтения", "Langue de lecture", "Idioma de leitura", "Lingua di lettura"},
  {"Fuente", "Source", "Источник", "Source", "Fonte", "Fonte"},
  {"Vista previa", "Preview", "Предпросмотр", "Aperçu", "Prévia", "Anteprima"},
  {"Idioma del contenido / Content language", "Idioma del contenido / Content language", "Язык контента", "Langue du contenu", "Idioma do conteúdo", "Lingua di lettura / Content language"},
  {"Fuente / Source", "Fuente / Source", "Источник", "Source", "Fonte", "Fonte / Source"},
  {"Espanol  (LeerCapitulo, InManga)", "Espanol  (LeerCapitulo, InManga)", "Испанский  (LeerCapitulo, InManga)", "Espagnol (LeerCapitulo, InManga)", "Espanhol (LeerCapitulo, InManga)", "Spagnolo  (LeerCapitulo, InManga)"},
  {"English  (MangaKatana, MangaPill)", "English  (MangaKatana, MangaPill)", "English  (MangaKatana, MangaPill)", "English  (MangaKatana, MangaPill)", "English  (MangaKatana, MangaPill)", "English  (MangaKatana, MangaPill)"},
  {"Espanol", "Espanol", "Испанский", "Espagnol", "Espanhol", "Spagnolo"},
  {"English", "English", "English", "English", "English", "English"},
  {"Russian", "Russian", "Русский", "Russe", "Russo", "Russo"},
  {"Horizontal", "Landscape", "Горизонтальный", "Paysage", "Horizontal", "Orizzontale"},
  {"Tiempo agotado", "Timed out", "Время истекло", "Délai dépassé", "Tempo esgotado", "Tempo scaduto"},
  {"No se pudieron cargar los capitulos.", "Could not load chapters.", "Не удалось загрузить главы.", "Impossible de charger les chapitres.", "Não foi possível carregar os capítulos.", "Impossibile caricare i capitoli."},
  {"Controles", "Controls", "Управление", "Commandes", "Controles", "Comandi"},
  {"Desplazar adelante", "Scroll forward", "Прокрутка вперёд", "Défiler vers l'avant", "Rolar para frente", "Scorri avanti"},
  {"Desplazar atras", "Scroll back", "Прокрутка назад", "Défiler vers l'arrière", "Rolar para trás", "Scorri indietro"},
  {"Zoom +", "Zoom +", "Масштаб +", "Zoom +", "Zoom +", "Zoom +"},
  {"Zoom -", "Zoom -", "Масштаб -", "Zoom -", "Zoom -", "Zoom -"},
  {"Modo de lectura", "Reading mode", "Режим чтения", "Mode de lecture", "Modo de leitura", "Modalità di lettura"},
  {"Normal", "Normal", "Обычный", "Normal", "Normal", "Normale"},
  {"Controles personalizados", "Custom controls", "Настраиваемое управление", "Commandes personnalisées", "Controles personalizados", "Comandi personalizzati"},
  {"Menu del lector", "Reader menu", "Меню чтения", "Menu de lecture", "Menu do leitor", "Menu lettore"},
  {"Capitulo siguiente", "Next chapter", "След. глава", "Chapitre suivant", "Próximo capítulo", "Capitolo successivo"},
  {"Capitulo anterior", "Previous chapter", "Пред. глава", "Chapitre précédent", "Capítulo anterior", "Capitolo precedente"},
  {"Salir del lector", "Exit reader", "Выйти из чтения", "Quitter la lecture", "Sair do leitor", "Esci dal lettore"},
  {"Cruceta arriba", "D-pad up", "Крестовина вверх", "Croix haut", "Direcional cima", "Croce su"},
  {"Cruceta abajo", "D-pad down", "Крестовина вниз", "Croix bas", "Direcional baixo", "Croce giù"},
  {"Cruceta izq.", "D-pad left", "Крестовина влево", "Croix gauche", "Direcional esquerda", "Croce sin."},
  {"Cruceta der.", "D-pad right", "Крестовина вправо", "Croix droite", "Direcional direita", "Croce des."},
  {"Circle Pad arriba", "Circle Pad up", "Circle Pad вверх", "Stick haut", "Circle Pad cima", "Circle Pad su"},
  {"Circle Pad abajo", "Circle Pad down", "Circle Pad вниз", "Stick bas", "Circle Pad baixo", "Circle Pad giù"},
  {"Circle Pad izq.", "Circle Pad left", "Circle Pad влево", "Stick gauche", "Circle Pad esquerda", "Circle Pad sin."},
  {"Circle Pad der.", "Circle Pad right", "Circle Pad вправо", "Stick droite", "Circle Pad direita", "Circle Pad des."},
  {"C-Stick arriba", "C-Stick up", "C-Stick вверх", "C-Stick haut", "C-Stick cima", "C-Stick su"},
  {"C-Stick abajo", "C-Stick down", "C-Stick вниз", "C-Stick bas", "C-Stick baixo", "C-Stick giù"},
  {"C-Stick izq.", "C-Stick left", "C-Stick влево", "C-Stick gauche", "C-Stick esquerda", "C-Stick sin."},
  {"C-Stick der.", "C-Stick right", "C-Stick вправо", "C-Stick droite", "C-Stick direita", "C-Stick des."},
  {"(predeterminado)", "(default)", "(по умолчанию)", "(par défaut)", "(padrão)", "(predefinito)"},
  {"Pulsa tecla...", "Press a key...", "Нажмите клавишу...", "Appuie sur une touche...", "Pressione uma tecla...", "Premi un tasto..."},
  {"Conflicto: ", "Conflict: ", "Конфликт: ", "Conflit : ", "Conflito: ", "Conflitto: "},
  {" usado por ", " used by ", " занято: ", " utilisé par ", " usado por ", " usato da "},
  {"A: intercambiar   B/SELECT/START: cancelar", "A: swap   B/SELECT/START: cancel", "A: обменять   B/SELECT/START: отмена", "A Échanger B/SELECT/START Annuler", "A Trocar B/SELECT/START Cancelar", "A: scambia   B/SELECT/START: annulla"},
  {"Pulsa una tecla para la acción", "Press one key for the selected action", "Нажмите клавишу для действия", "Appuie sur une touche pour l'action", "Pressione uma tecla para a ação", "Premi un tasto per l'azione"},
  {"Pulsa una tecla para asignarla", "Press a key to assign it", "Нажмите клавишу для назначения", "Appuie sur une touche à attribuer", "Pressione uma tecla para atribuir", "Premi un tasto da assegnare"},
  {"A: asignar   X: predeterminado   START: volver", "A: assign   X: defaults   START: back", "A: назначить   X: сброс   START: назад", "A Attribuer X Défauts START Retour", "A Atribuir X Padrão START Voltar", "A: assegna   X: predefiniti   START: esci"},
  {"A: asignar   X: predeterminado", "A: assign   X: defaults", "A: назначить   X: сброс", "A Attribuer X Défauts", "A Atribuir X Padrão", "A: assegna   X: predefiniti"},
  {"START: volver", "START: back", "START: назад", "START Retour", "START Voltar", "START: indietro"},
  {" no disponible. Probando ", " unavailable. Trying ", " недоступен. Пробуем ", " indisponible. Essai sur ", " indisponível. Tentando ", " non disponibile. Provo "},
  {"B  Volver", "B  Back", "B  Назад", "B Retour", "B Voltar", "B Indietro"},
  {"Red: ", "Network: ", "Сеть: ", "Réseau : ", "Rede: ", "Rete: "},
  {" / respuesta vacia o bloqueada", " / empty or blocked response", " / пустой или заблокированный ответ", " / réponse vide ou bloquée", " / resposta vazia ou bloqueada", " / risposta vuota o bloccata"},
  {"Pagina ", "Page ", "Страница ", "Page ", "Página ", "Pagina "},
  {" sin imagen compatible. Prueba otra fuente.", " has no compatible image. Try another source.", " без совместимого изображения. Попробуйте другой источник.", " sans image compatible. Essaie une autre source.", " sem imagem compatível. Tente outra fonte.", " senza immagine compatibile. Prova un'altra fonte."},
  {"Auto ", "Auto ", "Авто ", "Auto ", "Auto ", "Auto "},
  {"Eco ", "Eco ", "Эко ", "Eco ", "Eco ", "Eco "},
  {"GPU Auto", "GPU Auto", "GPU Авто", "GPU Auto", "GPU Auto", "GPU Auto"},
  {"CPU (fallback)", "CPU (fallback)", "CPU (резерв)", "CPU (secours)", "CPU (alternativo)", "CPU (riserva)"},
  {"Novedades / ReManga", "New releases / ReManga", "Новинки / ReManga", "Nouveautés / ReManga", "Novidades / ReManga", "Novità / ReManga"},
  {"Novedades / MangaLib", "New releases / MangaLib", "Новинки / MangaLib", "Nouveautés / MangaLib", "Novidades / MangaLib", "Novità / MangaLib"},
  {"Ruso  (ReManga)", "Russian  (ReManga)", "Русский  (ReManga)", "Russe (ReManga)", "Russo (ReManga)", "Russo  (ReManga)"},
  {"Ruso  (ReManga, MangaLib)", "Russian  (ReManga, MangaLib)", "Русский  (ReManga, MangaLib)", "Russe (ReManga, MangaLib)", "Russo (ReManga, MangaLib)", "Russo  (ReManga, MangaLib)"},
  {"Automático ruso", "Automatic Russian", "Авто русский", "Russe auto", "Russo auto", "Russo automatico"},
  {"Contenido de pago no disponible.", "Paid content unavailable.", "Платный контент недоступен.", "Contenu payant indisponible.", "Conteúdo pago indisponível.", "Contenuto a pagamento non disponibile."},
  {"No hay capitulos gratuitos.", "No free chapters available.", "Нет бесплатных глав.", "Aucun chapitre gratuit disponible.", "Nenhum capítulo gratuito disponível.", "Nessun capitolo gratuito."},
  {"No se pudo leer la respuesta.", "Could not read the response.", "Не удалось прочитать ответ.", "Réponse illisible.", "Não foi possível ler a resposta.", "Impossibile leggere la risposta."},
  {"Busqueda unificada", "Unified search", "Единый поиск", "Recherche unifiée", "Busca unificada", "Ricerca unificata"},
  {"Buscando en fuentes", "Searching sources", "Поиск по источникам", "Recherche des sources", "Buscando nas fontes", "Ricerca nelle fonti"},
  {"Disponible en ", "Available on ", "Доступно на ", "Disponible sur ", "Disponível em ", "Disponibile su "},
  {" y ", " and ", " и ", " et ", " e ", " e "},
  {"SELECT Cambiar fuente", "SELECT Switch source", "SELECT Сменить источник", "SELECT Changer source", "SELECT Trocar fonte", "SELECT Cambia fonte"},
  {"Fuente: ", "Source: ", "Источник: ", "Source : ", "Fonte: ", "Fonte: "},
  {"Cambiar fuente", "Switch source", "Сменить источник", "Changer de source", "Trocar fonte", "Cambia fonte"},
  {"Idioma del contenido distinto", "Different content language", "Другой язык контента", "Langue de contenu différente", "Idioma de conteúdo diferente", "Lingua di lettura diversa"},
  {"Cambiar y abrir", "Switch and open", "Сменить и открыть", "Changer et ouvrir", "Trocar e abrir", "Cambia e apri"},
  {"Sin resultados", "No results", "Нет результатов", "Aucun résultat", "Sem resultados", "Nessun risultato"},
  {"Novedades", "Latest", "Новинки", "Nouveautés", "Novidades", "Novità"},
  {"Proveedor no disponible", "Provider unavailable", "Источник недоступен", "Source indisponible", "Fonte indisponível", "Fonte non disponibile"},
  // R09-BOOKVIEW: dual-screen reading mode.
  {"Vista libro", "Book View", "Книжный вид", "Mode livre", "Modo livro", "Modalità libro"},
  {"Modo libro", "Book View", "Книжный режим", "Mode livre", "Modo livro", "Modalità libro"},
  {"Doble pantalla", "Dual Screen", "Двойной экран", "Double écran", "Tela dupla", "Doppio schermo"},
  {"Cargando pareja", "Loading pair", "Загрузка пары", "Chargement des deux pages", "Carregando duas páginas", "Caricamento coppia"},
  // R10-MULTIDOWNLOAD: multi-select chapter list and sequential queue.
  {"Descarga multiple", "Multi-download", "Множественная загрузка", "Téléchargement multiple", "Download múltiplo", "Download multiplo"},
  {"Capitulo ", "Chapter ", "Глава ", "Chapitre ", "Capítulo ", "Capitolo "},
  {"Hechos: ", "Done: ", "Готово: ", "Terminés : ", "Concluídos: ", "Completati: "},
  {"Fallidos: ", "Failed: ", "Ошибки: ", "Échecs : ", "Falhas: ", "Falliti: "},
  {"Pendientes: ", "Pending: ", "Ожидают: ", "En attente : ", "Pendentes: ", "In attesa: "},
  {"Progreso del capitulo", "Chapter progress", "Прогресс главы", "Progression du chapitre", "Progresso do capítulo", "Progresso capitolo"},
  {"Progreso total", "Total progress", "Общий прогресс", "Progression totale", "Progresso total", "Progresso totale"},
  {"Cola de descarga", "Download queue", "Очередь загрузки", "File de téléchargement", "Fila de downloads", "Coda download"},
  {"Actual: ", "Current: ", "Текущая: ", "En cours : ", "Atual: ", "Attuale: "},
  {"Cola secuencial: un capitulo cada vez", "Sequential queue: one chapter at a time", "Очередь: по одной главе", "File séquentielle : un chapitre à la fois", "Fila sequencial: um capítulo por vez", "Coda sequenziale: un capitolo alla volta"},
  {"Continuar descarga interrumpida", "Continue interrupted download", "Продолжить прерванную загрузку", "Reprendre un téléchargement interrompu", "Continuar download interrompido", "Riprendi download interrotto"},
  {"Reanudar", "Resume", "Продолжить", "Reprendre", "Retomar", "Riprendi"},
  {"Descartar", "Discard", "Отменить", "Abandonner", "Descartar", "Scarta"},
  {"Sin espacio en la SD para la cola.", "Not enough SD space for the queue.", "Недостаточно места на SD для очереди.", "Espace insuffisant sur la SD.", "Espaço insuficiente no SD.", "Spazio insufficiente sulla SD per la coda."},
  {"Reintentando", "Retrying", "Повтор", "Nouvelle tentative", "Tentando novamente", "Nuovo tentativo"},
  {"Cola pausada: se puede continuar.", "Queue paused: you can continue later.", "Очередь приостановлена: можно продолжить.", "File en pause : reprise possible plus tard.", "Fila pausada: retome mais tarde.", "Coda in pausa: puoi riprendere più tardi."},
  {"Cola terminada con errores.", "Queue finished with errors.", "Очередь завершена с ошибками.", "File terminée avec des erreurs.", "Fila concluída com erros.", "Coda terminata con errori."},
  {"Cola completada.", "Queue complete.", "Очередь завершена.", "File terminée.", "Fila concluída.", "Coda completata."},
  {"Marcados: ", "Marked: ", "Отмечено: ", "Marqués : ", "Marcados: ", "Selezionati: "},
  {"A:Marcar X:Rango SELECT:Todo START:Nada Y:Iniciar B:Cancelar", "A:Mark X:Range SELECT:All START:None Y:Start B:Cancel", "A:Отм. X:Диап. SELECT:Все START:Нет Y:Начать B:Отмена", "A Marquer X Plage SELECT Tous START Aucun Y Lancer B Annuler", "A Marcar X Faixa SELECT Todos START Nenhum Y Iniciar B Cancelar", "A:Sel. X:Intervallo SELECT:Tutti START:Nessuno Y:Avvia B:Annulla"},
  {"Varios", "Multi", "Выбор", "Multi", "Múltiplo", "Multiplo"},
  {"Rango", "Range", "Диапазон", "Plage", "Faixa", "Intervallo"},
  {"Todo", "All", "Все", "Tous", "Todos", "Tutti"},
  {"Nada", "None", "Ничего", "Aucun", "Nenhum", "Nessuno"},
  {"Iniciar", "Start", "Начать", "Lancer", "Iniciar", "Avvia"},
  {"Ningun capitulo seleccionado.", "No chapter selected.", "Глава не выбрана.", "Aucun chapitre sélectionné.", "Nenhum capítulo selecionado.", "Nessun capitolo selezionato."},
  {"A  Abrir","A Open","A Открыть","A Ouvrir","A Abrir", "A Apri"},
  {"Descarga cancelada.","Download cancelled.","Загрузка отменена.","Téléchargement annulé.","Download cancelado.", "Download annullato."},
  {"Error","Error","Ошибка","Erreur","Erro", "Errore"},
  {"Toca aqui o B  Cancelar", "Tap here or B  Cancel", "Нажмите сюда или B  Отмена", "Touche ici ou B Annuler", "Toque aqui ou B Cancelar", "Tocca qui o B Annulla"},
};
static const size_t kTextEntryCount = sizeof(kTextEntries) / sizeof(kTextEntries[0]);

inline const TextEntry *Entries(size_t &count) { count = kTextEntryCount; return kTextEntries; }

inline const char *TextFor(Lang lang, const TextEntry &e) {
  if (lang == Lang::Ru) return (e.ru && e.ru[0]) ? e.ru : e.en;
  if (lang == Lang::En) return e.en;
  if (lang == Lang::Fr) return e.fr;
  if (lang == Lang::PtBr) return e.pt;
  if (lang == Lang::It) return e.it;
  return e.es;
}

// Sort once, using fixed arrays; preserve original first-match semantics
// even if a future translation table includes duplicate keys. Prefixes retain
// declaration order. Unknown manga titles now allocate no temporary key strings.
struct TranslationIndex {
  std::array<size_t,kTextEntryCount> exact;
  std::array<size_t,kTextEntryCount> prefix;
  std::array<size_t,kTextEntryCount> length;
  size_t prefixCount;
  TranslationIndex():prefixCount(0) {
    for(size_t i=0;i<kTextEntryCount;++i) {
      exact[i]=i;
      length[i]=std::strlen(kTextEntries[i].es);
      if(length[i]&&kTextEntries[i].es[length[i]-1]==' ') prefix[prefixCount++]=i;
    }
    std::sort(exact.begin(),exact.end(),[](size_t a,size_t b){
      const int c=std::strcmp(kTextEntries[a].es,kTextEntries[b].es);
      return c<0||(c==0&&a<b);
    });
  }
};
inline const TranslationIndex& GetTranslationIndex() {
  static const TranslationIndex index;
  return index;
}
inline int TranslateStringIndex(const string& s) {
  const auto &idx=GetTranslationIndex();
  auto it=std::lower_bound(idx.exact.begin(),idx.exact.end(),s,[](size_t n,const string& key){
    return key.compare(kTextEntries[n].es)>0;
  });
  return it!=idx.exact.end()&&s==kTextEntries[*it].es?int(*it):-1;
}
inline string Translate(Lang lang, const string &s) {
  if (lang == Lang::Es) return s;
  const int exact=TranslateStringIndex(s);
  if(exact>=0)return TextFor(lang,kTextEntries[exact]);
  const auto &idx=GetTranslationIndex();
  for(size_t p=0;p<idx.prefixCount;++p) {
    const size_t i=idx.prefix[p],n=idx.length[i];
    if(s.size()>=n&&s.compare(0,n,kTextEntries[i].es,n)==0)
      return string(TextFor(lang,kTextEntries[i]))+s.substr(n);
  }
  return s;
}
// Static-pointer lookup for the custom controls submenu.
inline int TranslateCStrIndex(const char *es) {
  if(!es)return -1;
  const auto &idx=GetTranslationIndex();
  auto it=std::lower_bound(idx.exact.begin(),idx.exact.end(),es,[](size_t n,const char* key){
    return std::strcmp(kTextEntries[n].es,key)<0;
  });
  return it!=idx.exact.end()&&std::strcmp(kTextEntries[*it].es,es)==0?int(*it):-1;
}
inline const char *TranslateCStr(Lang lang, const char *es) {
  const int i = TranslateCStrIndex(es);
  if (i < 0) return es;
  return TextFor(lang, kTextEntries[i]);
}

inline bool UiLanguageAvailable(Lang lang) {
  if (lang == Lang::Es || lang == Lang::En) return true;
  return (lang == Lang::Ru && kRussianReady) || lang == Lang::Fr || lang == Lang::PtBr || lang == Lang::It;
}

inline const std::vector<Lang> &AvailableUiLanguages() {
  static std::vector<Lang> list = []() {
    std::vector<Lang> v;
    if (UiLanguageAvailable(Lang::Es)) v.push_back(Lang::Es);
    if (UiLanguageAvailable(Lang::En)) v.push_back(Lang::En);
    if (UiLanguageAvailable(Lang::Ru)) v.push_back(Lang::Ru);
    if (UiLanguageAvailable(Lang::Fr)) v.push_back(Lang::Fr);
    if (UiLanguageAvailable(Lang::PtBr)) v.push_back(Lang::PtBr);
    if (UiLanguageAvailable(Lang::It)) v.push_back(Lang::It);
    return v;
  }();
  return list;
}

inline bool parseUiCode(const List& stored, Lang& out) {
 if(stored.size()!=1)return false;
 for(auto l:AvailableUiLanguages())if(stored[0]==Code(l)){out=l;return true;}
 return false;
}

inline const char *UiLanguageLabel(Lang lang) {
  return lang == Lang::En ? "English" : lang == Lang::Ru ? "Russian" : lang == Lang::Fr ? "Français" : lang == Lang::PtBr ? "Português (Brasil)" : lang == Lang::It ? "Italiano" : "Espanol";
}

} // namespace locale
} // namespace m3

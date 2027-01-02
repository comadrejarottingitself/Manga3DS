/*
    3dslibris - prefs.cpp
    Adapted from dslibris for Nintendo 3DS.

    Original attribution (dslibris): Ray Haleblian, GPLv2+.
    Modified for Nintendo 3DS by Rigle.

    Changes by Rigle (summary):
    - Persist and restore 3DS-specific options (color mode, orientation, fonts).
    - Clamp legacy margin values to sensible 3DS screen bounds.
    - Keep per-book reading progress and bookmark state in PREFSPATH.
*/

#include "settings/prefs.h"
#include "settings/prefs_file_utils.h"
#include <cerrno>
#include <cstdarg>
#include <cstdio>

#include "3ds.h"
#include "app/app.h"
#include "shared/debug_log.h"
#include "shared/sd_space_monitor.h"

#include "book/book.h"
#include "book/book_xml.h"
#include "formats/common/xml_parse_utils.h"
#include "library/browser_view_utils.h"
#include "reader/reader_control_scheme.h"
#include "shared/path_constants.h"
#include "shared/network_buffer_guard.h"
#include "shared/orientation_utils.h"
#include "manga_reader_options.h"
#include "shared/utf8_utils.h"
#include "settings/font_config_utils.h"
#include "settings/prefs_style_value_utils.h"
#include "settings/screen_idle_prefs_utils.h"
#include "sys/stat.h"
#include "sys/time.h"
#include "ui/text_limits.h"
#include <stdio.h>
#include <sys/param.h>
#include <memory>
#include <new>
#include <string>
#include <vector>

#ifndef RECENT_BOOKS_TRACE
#define RECENT_BOOKS_TRACE 0
#endif

#define PARSEBUFSIZE 1024 * 64

namespace {

using settings::ClampLineSpacingSetting;

static void ApplyParagraphPreferences(
    App *app, Text *ts, const settings::ParagraphPreferences &values) {
  app->reader_layout.paragraph_spacing = values.spacing;
  app->reader_layout.paragraph_indent = values.indent;
  app->reader_layout.line_spacing = values.line_spacing;
  if (values.line_spacing_specified)
    ts->linespacing = values.line_spacing;
  app->reader_layout.publisher_text_indent = values.publisher_text_indent;
  app->reader_layout.publisher_block_margins = values.publisher_block_margins;
  app->reader_layout.publisher_horizontal_margins = values.publisher_horizontal_margins;
  app->reader_layout.text_align_mode = values.text_align_mode;
  app->reader_layout.hyphenation = values.hyphenation;
}

}

namespace xml::prefs {

static bool MatchesBookFilename(const char *book_filename,
                                const char *prefs_filename) {
  if (!book_filename || !prefs_filename)
    return false;
  if (strcasecmp(book_filename, prefs_filename) == 0)
    return true;

  const std::string book_norm =
      utf8_utils::NormalizeFsFilenameForIo(book_filename);
  const std::string prefs_norm =
      utf8_utils::NormalizeFsFilenameForIo(prefs_filename);
  if (book_norm.empty() || prefs_norm.empty())
    return false;
  return strcasecmp(book_norm.c_str(), prefs_norm.c_str()) == 0;
}

void start(void *data, const XML_Char *name, const XML_Char **attr) {
  // Central XML dispatcher for preference tags.
  // Each branch maps one persisted element into runtime App/Text state.
  parsedata_t *p = (parsedata_t *)data;
  if (!p->prefs || !p->ts)
    return;
  App *app = p->prefs->GetApp();
  if (!app)
    return;
  Text *ts = p->ts;
  int position = 0; //! Page position in book.
  char filename[MAXPATHLEN];
  char folder[MAXPATHLEN];
  bool current = false;
  int i;

  if (!strcmp(name, "library")) {
    for (i = 0; attr[i]; i += 2)
      if (!strcmp(attr[i], "modtime"))
        p->prefs->modtime = atoi(attr[i + 1]);
  } else if (!strcmp(name, "screen")) {
    int portrait_orientation = app->portrait_orientation;
    bool landscape = app->landscape;
    for (i = 0; attr[i]; i += 2) {
      if (!strcmp(attr[i], "brightness")) {
        // Ignored on 3DS (brightness is system-managed).
      } else if (!strcmp(attr[i], "colorMode")) {
        int mode = atoi(attr[i + 1]);
        app->colorMode = mode;
        ts->SetColorMode(mode);
        UiButtonSkin_SetColorMode(mode);
      } else if (!strcmp(attr[i], "flip")) {
        portrait_orientation = atoi(attr[i + 1])
                                   ? orientation_utils::ORIENT_TURNED_RIGHT
                                   : orientation_utils::ORIENT_TURNED_LEFT;
      } else if (!strcmp(attr[i], "landscape")) {
        landscape = atoi(attr[i + 1]) != 0;
      }
    }
    app->portrait_orientation = (u8)portrait_orientation;
    app->landscape = landscape;
    app->reader_layout.orientation = landscape ? orientation_utils::ORIENT_LANDSCAPE
                                 : app->portrait_orientation;
    // R09-BOOKVIEW: Book View only lives in the portrait geometry.
    manga_reader::options().book_view =
        !landscape && p->prefs->fixed_layout_book_view;
    manga_reader::options().dual_screen =
        landscape && p->prefs->fixed_layout_dual_screen;
  } else if (!strcmp(name, "paragraph")) {
    const settings::ParagraphPreferences current = {
        app->reader_layout.paragraph_spacing, app->reader_layout.paragraph_indent, app->reader_layout.line_spacing,
        app->reader_layout.publisher_text_indent, app->reader_layout.publisher_block_margins,
        app->reader_layout.publisher_horizontal_margins, false,
        app->reader_layout.text_align_mode, app->reader_layout.hyphenation};
    const settings::ParagraphPreferences values =
        settings::ParseParagraphPreferences(attr, current);
    ApplyParagraphPreferences(app, ts, values);
  } else if (!strcmp(name, "font")) {
    bool has_fallback_attrs = false;
    for (i = 0; attr[i]; i += 2) {
      if (!strcmp(attr[i], "fallback1") || !strcmp(attr[i], "fallback2") ||
          !strcmp(attr[i], "fallback3") || !strcmp(attr[i], "fallback4")) {
        has_fallback_attrs = true;
        break;
      }
    }
    if (has_fallback_attrs)
      ts->ClearFallbackFonts();

    for (i = 0; attr[i]; i += 2) {
      if (!strcmp(attr[i], "size")) {
        app->reader_layout.font_size = ClampTextPixelSize(atoi(attr[i + 1]));
        ts->SetPixelSize((u8)app->reader_layout.font_size);
      }
      else if (!strcmp(attr[i], "fallback1") && strlen(attr[i + 1]))
        ts->SetFallbackFontFile(0, attr[i + 1]);
      else if (!strcmp(attr[i], "fallback2") && strlen(attr[i + 1]))
        ts->SetFallbackFontFile(1, attr[i + 1]);
      else if (!strcmp(attr[i], "fallback3") && strlen(attr[i + 1]))
        ts->SetFallbackFontFile(2, attr[i + 1]);
      else if (!strcmp(attr[i], "fallback4") && strlen(attr[i + 1]))
        ts->SetFallbackFontFile(3, attr[i + 1]);
      else if (!strcmp(attr[i], "path")) {
        if (strlen(attr[i + 1])) {
          p->prefs->font_dir_pref = std::string(attr[i + 1]);
          app->fontdir = std::string(attr[i + 1]);
          ts->SetFontDir(app->fontdir);
        }
      } else {
        u8 style = 0;
        if (font_config_utils::StyleFromFontPrefAttr(attr[i], &style))
          ts->SetFontFile((char *)attr[i + 1], style);
      }
    }
    if (has_fallback_attrs)
      ts->AutoLoadFallbackFonts();
  } else if (!strcmp(name, "books")) {
    for (i = 0; attr[i]; i += 2) {
      if (!strcmp(attr[i], "reopen"))
        // For prefs where reopen was a string,
        // reopen will get turned off.
        app->reopen = atoi(attr[i + 1]);
      else if (!strcmp(attr[i], "path")) {
        if (strlen(attr[i + 1])) {
          p->prefs->book_dir_pref = std::string(attr[i + 1]);
          app->bookdir = std::string(attr[i + 1]);
        }
      }
    }
  } else if (!strcmp(name, "book")) {
    strcpy(filename, "");
    strcpy(folder, "");
    p->book = NULL;
    current = false;
    position = 0;
    bool mobi_line_wrap_fix = false;
    int style_font_size = -1;
    int style_line_spacing = -1;
    int style_paragraph_spacing = -1;
    int style_publisher_text_indent = -1;
    int style_publisher_block_margins = -1;
    int style_publisher_horizontal_margins = -1;
    int style_text_align = -1;
    uint32_t last_opened = 0;
    for (i = 0; attr[i]; i += 2) {
      if (!strcmp(attr[i], "file"))
        snprintf(filename, sizeof(filename), "%s", attr[i + 1]);
      if (!strcmp(attr[i], "folder"))
        snprintf(folder, sizeof(folder), "%s", attr[i + 1]);
      if (!strcmp(attr[i], "page"))
        position = atoi(attr[i + 1]);
      if (!strcmp(attr[i], "mobiLineWrapFix"))
        mobi_line_wrap_fix = atoi(attr[i + 1]) != 0;
      if (!strcmp(attr[i], "fontSize"))
        style_font_size = ClampTextPixelSize(atoi(attr[i + 1]));
      if (!strcmp(attr[i], "lineSpacing"))
        style_line_spacing = ClampLineSpacingSetting(atoi(attr[i + 1]));
      if (!strcmp(attr[i], "paragraphSpacing"))
        style_paragraph_spacing = atoi(attr[i + 1]);
      if (!strcmp(attr[i], "publisherTextIndent"))
        style_publisher_text_indent = atoi(attr[i + 1]) != 0 ? 1 : 0;
      if (!strcmp(attr[i], "publisherBlockMargins"))
        style_publisher_block_margins = atoi(attr[i + 1]) != 0 ? 1 : 0;
      if (!strcmp(attr[i], "textAlign")) {
        const int v = atoi(attr[i + 1]);
        style_text_align = (v >= 0 && v <= 2) ? v : -1;
      }
      if (!strcmp(attr[i], "lastOpened"))
        last_opened = (uint32_t)atol(attr[i + 1]);
      if (!strcmp(attr[i], "current")) {
        // Should warn if multiple books are current...
        // the last current book will win.
        if (atoi(attr[i + 1]))
          current = true;
      }
    }

    style_publisher_horizontal_margins =
        settings::ReadPublisherHorizontalMargins(
            attr, style_publisher_block_margins);

    if (filename[0] && last_opened > 0)
      p->prefs->RememberSavedLastOpened(folder, filename, last_opened);
    if (filename[0]) {
      p->prefs->RememberSavedBookState(
          folder, filename, position, mobi_line_wrap_fix,
          style_font_size, style_line_spacing,
          style_paragraph_spacing, style_publisher_text_indent,
          style_publisher_block_margins,
          style_publisher_horizontal_margins, last_opened, style_text_align);
      p->prefs->BeginSavedBookBookmarks(folder, filename);
    }

    // Find the book index for this library entry and set parsing context.
    // Subsequent <bookmark> tags attach to p->book until </book>.
    Book *matched = NULL;
    if (current) {
      p->prefs->SetPendingCurrentBookRestore(
          folder, filename, position, mobi_line_wrap_fix,
          style_font_size, style_line_spacing,
          style_paragraph_spacing, style_publisher_text_indent,
          style_publisher_block_margins,
          style_publisher_horizontal_margins, style_text_align);
    } else {
      std::vector<Book *>::iterator it;
      for (it = app->books.begin(); it < app->books.end(); it++) {
        const char *bookname = (*it)->GetFileName();
        if (MatchesBookFilename(bookname, filename) &&
            (!folder[0] || !strcmp((*it)->GetFolderName(), folder))) {
          matched = *it;
          break;
        }
      }
    }

    if (matched) {
      // bookmark tags will refer to this.
      p->book = matched;
      // Per-book render fixes live alongside progress/bookmarks in prefs.
      matched->SetMobiLineWrapFix(mobi_line_wrap_fix);
      matched->SetStyleFontSizeOverride(style_font_size);
      matched->SetStyleLineSpacingOverride(style_line_spacing);
      matched->SetStyleParagraphSpacingOverride(style_paragraph_spacing);
      matched->SetStylePublisherTextIndentOverride(style_publisher_text_indent);
      matched->SetStylePublisherBlockMarginsOverride(style_publisher_block_margins);
      matched->SetStylePublisherHorizontalMarginsOverride(
          style_publisher_horizontal_margins);
      matched->SetStyleTextAlignOverride(style_text_align);
      if (last_opened > 0)
        matched->SetLastOpenedTime(last_opened);
#if RECENT_BOOKS_TRACE
      DBG_LOGF(app, "recently-opened: read lastOpened=%lu matched=%s file=\"%s\"",
               (unsigned long)last_opened,
               matched ? "yes" : "no",
               filename);
#endif

      if (current) {
        // Set this book as current.
        app->SetCurrentBook(matched);
        app->SetSelectedBook(matched);
      }
      if (position)
        // Set current page in this book.
        matched->SetPosition(position - 1);
    }
  } else if (!strcmp(name, "bookmark")) {
    for (i = 0; attr[i]; i += 2) {
      if (!strcmp(attr[i], "page"))
        position = atoi(attr[i + 1]);
    }

    if (p->book) {
      p->book->GetBookmarks().push_back(position - 1);
    } else if (p->prefs) {
      p->prefs->AddPendingCurrentBookBookmark(position - 1);
    }
    if (p->prefs && position > 0)
      p->prefs->RememberSavedBookBookmark(position - 1);
  } else if (!strcmp(name, "margin")) {
    for (i = 0; attr[i]; i += 2) {
      if (!strcmp(attr[i], "left"))
        ts->margin.left = atoi(attr[i + 1]);
      if (!strcmp(attr[i], "right"))
        ts->margin.right = atoi(attr[i + 1]);
      if (!strcmp(attr[i], "top"))
        ts->margin.top = atoi(attr[i + 1]);
      if (!strcmp(attr[i], "bottom")) {
        int parsedBottom = atoi(attr[i + 1]);
        // 3DS screens are 400/320px tall; legacy DS values like 65 leave too
        // much blank area, especially on the 320px screen.
        ts->margin.bottom = MIN(MAX(parsedBottom, 16), 36);
      }
    }
  } else if (!strcmp(name, "option")) {
    for (i = 0; attr[i]; i += 2) {
      if (!strcmp(attr[i], "swapshoulder"))
        p->prefs->swapshoulder = atoi(attr[i + 1]);
      if (!strcmp(attr[i], "time24h"))
        p->prefs->time24h = atoi(attr[i + 1]);
      if (!strcmp(attr[i], "showTimeRemaining"))
        p->prefs->show_time_remaining = atoi(attr[i + 1]) != 0;
      if (!strcmp(attr[i], "browserView")) {
        p->prefs->browser_view_mode =
            browser_view_utils::ParsePrefValue(attr[i + 1]);
      }
      if (!strcmp(attr[i], "fixedLayoutWideTopScreen"))
        p->prefs->fixed_layout_wide_top_screen = atoi(attr[i + 1]) != 0;
      if (!strcmp(attr[i], "fixedLayoutRtl")) {
        p->prefs->fixed_layout_rtl = atoi(attr[i + 1]) != 0;
      }
      if (!strcmp(attr[i], "bookView")) {
        p->prefs->fixed_layout_book_view = atoi(attr[i + 1]) != 0;
      }
      if (!strcmp(attr[i], "dualScreen")) {
        p->prefs->fixed_layout_dual_screen = atoi(attr[i + 1]) != 0;
      }
      if (!strcmp(attr[i], "circlePadPageTurn")) {
        p->prefs->circle_pad_page_turn = atoi(attr[i + 1]) != 0;
      }
      if (!strcmp(attr[i], "disableEbookImages"))
        p->prefs->disable_ebook_images = atoi(attr[i + 1]) != 0;
      if (!strcmp(attr[i], "controlsPortrait"))
        p->prefs->control_scheme_portrait =
            (uint8_t)ClampControlScheme(atoi(attr[i + 1]));
      if (!strcmp(attr[i], "dimScreensMin"))
        p->prefs->dim_screens_min = settings::NearestDimScreensMin(atoi(attr[i + 1]));
      if (!strcmp(attr[i], "screensOffMin"))
        p->prefs->screens_off_min = settings::NearestScreensOffMin(atoi(attr[i + 1]));
      if (!strcmp(attr[i], "lastSeenVersion"))
        p->prefs->last_seen_version = attr[i + 1];
      if (!strcmp(attr[i], "controlsLandscape"))
        p->prefs->control_scheme_landscape =
            (uint8_t)ClampControlScheme(atoi(attr[i + 1]));
      if (!strcmp(attr[i], "ctrlPageNext"))
        p->prefs->ctrl_page_next =
            (uint8_t)((atoi(attr[i + 1]) >= 0 &&
                       atoi(attr[i + 1]) <= (int)reader_custom_bindings::PhysKey::KEY_NONE)
                          ? atoi(attr[i + 1])
                          : (int)reader_custom_bindings::PhysKey::KEY_NONE);
      if (!strcmp(attr[i], "ctrlPagePrev"))
        p->prefs->ctrl_page_prev =
            (uint8_t)((atoi(attr[i + 1]) >= 0 &&
                       atoi(attr[i + 1]) <= (int)reader_custom_bindings::PhysKey::KEY_NONE)
                          ? atoi(attr[i + 1])
                          : (int)reader_custom_bindings::PhysKey::KEY_NONE);
      if (!strcmp(attr[i], "ctrlScrollNext"))
        p->prefs->ctrl_scroll_next =
            (uint8_t)((atoi(attr[i + 1]) >= 0 &&
                       atoi(attr[i + 1]) <= (int)reader_custom_bindings::PhysKey::KEY_NONE)
                          ? atoi(attr[i + 1])
                          : (int)reader_custom_bindings::PhysKey::KEY_NONE);
      if (!strcmp(attr[i], "ctrlScrollPrev"))
        p->prefs->ctrl_scroll_prev =
            (uint8_t)((atoi(attr[i + 1]) >= 0 &&
                       atoi(attr[i + 1]) <= (int)reader_custom_bindings::PhysKey::KEY_NONE)
                          ? atoi(attr[i + 1])
                          : (int)reader_custom_bindings::PhysKey::KEY_NONE);
      if (!strcmp(attr[i], "ctrlZoomIn"))
        p->prefs->ctrl_zoom_in =
            (uint8_t)((atoi(attr[i + 1]) >= 0 &&
                       atoi(attr[i + 1]) <= (int)reader_custom_bindings::PhysKey::KEY_NONE)
                          ? atoi(attr[i + 1])
                          : (int)reader_custom_bindings::PhysKey::KEY_NONE);
      if (!strcmp(attr[i], "ctrlZoomOut"))
        p->prefs->ctrl_zoom_out =
            (uint8_t)((atoi(attr[i + 1]) >= 0 &&
                       atoi(attr[i + 1]) <= (int)reader_custom_bindings::PhysKey::KEY_NONE)
                          ? atoi(attr[i + 1])
                          : (int)reader_custom_bindings::PhysKey::KEY_NONE);
      if (!strcmp(attr[i], "ctrlReadingMode"))
        p->prefs->ctrl_reading_mode =
            (uint8_t)((atoi(attr[i + 1]) >= 0 &&
                       atoi(attr[i + 1]) <= (int)reader_custom_bindings::PhysKey::KEY_NONE)
                          ? atoi(attr[i + 1])
                          : (int)reader_custom_bindings::PhysKey::KEY_NONE);
      if (!strcmp(attr[i], "ctrlReaderMenu"))
        p->prefs->ctrl_reader_menu =
            (uint8_t)((atoi(attr[i + 1]) >= 0 &&
                       atoi(attr[i + 1]) <= (int)reader_custom_bindings::PhysKey::KEY_NONE)
                          ? atoi(attr[i + 1])
                          : (int)reader_custom_bindings::PhysKey::KEY_NONE);
      if (!strcmp(attr[i], "ctrlChapterNext"))
        p->prefs->ctrl_chapter_next =
            (uint8_t)((atoi(attr[i + 1]) >= 0 &&
                       atoi(attr[i + 1]) <= (int)reader_custom_bindings::PhysKey::KEY_NONE)
                          ? atoi(attr[i + 1])
                          : (int)reader_custom_bindings::PhysKey::KEY_NONE);
      if (!strcmp(attr[i], "ctrlChapterPrev"))
        p->prefs->ctrl_chapter_prev =
            (uint8_t)((atoi(attr[i + 1]) >= 0 &&
                       atoi(attr[i + 1]) <= (int)reader_custom_bindings::PhysKey::KEY_NONE)
                          ? atoi(attr[i + 1])
                          : (int)reader_custom_bindings::PhysKey::KEY_NONE);
      if (!strcmp(attr[i], "ctrlExitReader"))
        p->prefs->ctrl_exit_reader =
            (uint8_t)((atoi(attr[i + 1]) >= 0 &&
                       atoi(attr[i + 1]) <= (int)reader_custom_bindings::PhysKey::KEY_NONE)
                          ? atoi(attr[i + 1])
                          : (int)reader_custom_bindings::PhysKey::KEY_NONE);
      if (!strcmp(attr[i], "librarySortMode")) {
        int m = atoi(attr[i + 1]);
        if (m >= 0 && m < LIBRARY_SORT_COUNT)
          p->prefs->library_sort_mode = static_cast<LibrarySortMode>(m);
      }
    }
  }
}

void end(void *data, const char *name) {
  //! Exit element callback for the prefs file.
  parsedata_t *p = (parsedata_t *)data;
  if (!strcmp(name, "book")) {
    if (p->prefs)
      p->prefs->EndSavedBookBookmarks();
    p->book = NULL;
    if (p->prefs)
      p->prefs->EndPendingCurrentBookRestoreEntry();
  }
}

} // namespace xml::prefs

namespace {

static std::string XmlEscapeAttr(const char *value) {
  if (!value)
    return std::string();
  std::string out;
  const size_t len = strlen(value);
  out.reserve(len + (len / 4));
  for (size_t i = 0; i < len; i++) {
    const unsigned char c = (unsigned char)value[i];
    if (c < 0x20 && c != '\t' && c != '\n' && c != '\r') {
      // XML 1.0 forbids most C0 control chars in attributes.
      out.push_back(' ');
      continue;
    }
    switch (c) {
    case '&':
      out += "&amp;";
      break;
    case '<':
      out += "&lt;";
      break;
    case '>':
      out += "&gt;";
      break;
    case '"':
      out += "&quot;";
      break;
    case '\'':
      out += "&apos;";
      break;
    default:
      out.push_back(c);
      break;
    }
  }
  return out;
}

} // namespace

// Preserve each invalid file; never discard an older forensic copy or
// overwrite a non-regular path. FAT rename requires a free destination.
static bool MoveAside(const std::string &path, const std::string &aside) {
  struct stat src{};errno=0;
  if(stat(path.c_str(),&src)!=0)return errno==ENOENT;
  if(!S_ISREG(src.st_mode))return false;
  for(int n=1;n<=10;++n){
    const std::string dest=aside+(n==1?std::string():"."+std::to_string(n));
    struct stat st{};errno=0;
    if(stat(dest.c_str(),&st)==0){if(!S_ISREG(st.st_mode))return false;continue;}
    if(errno!=ENOENT)return false;
    return rename(path.c_str(),dest.c_str())==0;
  }
  return false;
}

Prefs::Prefs(App *_app) {
  app = _app ? _app : App::GetInstance();
  Init();
}
Prefs::~Prefs() {}

//! \return 0: success, 255: file open failure, 254: no bytes read, 253: parse
//! failure.
//! Returns XML_ERROR_NO_MEMORY if the parser state cannot be allocated.
int Prefs::Read() {
  // Only a fully validated load (or confirmed missing/corrupt copies)
  // permits future writes. Allocation or I/O failure is not corruption.
  write_blocked_=true;
  int err = 0;
  ClearPendingCurrentBookRestore();
  last_opened_by_book_key.clear();
  saved_state_by_book_key.clear();

  const std::string main_path = paths::GetPrefsFile();
  const std::string backup_path = paths::GetPrefsBackupFile();
  enum { kValid, kMissing, kCorrupt, kUnavailable };
  constexpr size_t maxPrefsBytes=8u*1024u*1024u;
  // Validate a whole file before attributes reach the application. Treat
  // parser resource/I/O failure separately from malformed XML.
  int probe_error=0;size_t probe_size=0;
  auto Probe = [&](const std::string &path) -> int {
    probe_size=0;
    FILE *probe=fopen(path.c_str(),"rb");
    if(!probe){probe_error=255;return errno==ENOENT?kMissing:kUnavailable;}
    struct stat st{};
    if(fstat(fileno(probe),&st)!=0||!S_ISREG(st.st_mode)||st.st_size<0||(uint64_t)st.st_size>maxPrefsBytes){fclose(probe);probe_error=255;return kUnavailable;}
    probe_size=(size_t)st.st_size;
    if(!network_buffer_guard::Allow(0,probe_size*2+(size_t)PARSEBUFSIZE*2,maxPrefsBytes*2+(size_t)PARSEBUFSIZE*2,false)){fclose(probe);probe_error=XML_ERROR_NO_MEMORY;return kUnavailable;}
    xml_parse_utils::XmlParserOptions check;
    check.unknown_encoding=xml::book::unknown;
    xml_parse_utils::XmlParseResult checked=xml_parse_utils::ParseXmlFileStream(probe,check,PARSEBUFSIZE);
    const bool read_failed=ferror(probe)!=0;const bool close_failed=fclose(probe)!=0;
    if(read_failed||close_failed||checked.error_code==XML_ERROR_NO_MEMORY){probe_error=checked.error_code==XML_ERROR_NO_MEMORY?XML_ERROR_NO_MEMORY:255;return kUnavailable;}
    if(!checked.ok){probe_error=(int)checked.error_code;return kCorrupt;}
    if(checked.bytes_consumed!=probe_size){probe_error=255;return kUnavailable;}
    return kValid;
  };

  std::unique_ptr<parsedata_t> pdata_owner(new (std::nothrow) parsedata_t);
  if (!pdata_owner)
    return XML_ERROR_NO_MEMORY;

  const int main_state=Probe(main_path);
  const int main_error=probe_error;
  const char*source_path=main_path.c_str();size_t source_size=probe_size;
  main_corrupt_=false;main_quarantine_=false;backup_quarantine_=false;
  font_dir_pref.clear();book_dir_pref.clear();
  if(main_state==kUnavailable)return main_error;
  if(main_state!=kValid){
    const int backup_state=Probe(backup_path);
    if(backup_state==kUnavailable)return probe_error;
    if(backup_state==kValid){
      source_path=backup_path.c_str();source_size=probe_size;
      // Preserve the damaged primary separately, so a save cannot rotate
      // it over the only valid backup.
      main_quarantine_=main_state==kCorrupt;
    }else{
      main_quarantine_=main_state==kCorrupt;backup_quarantine_=backup_state==kCorrupt;
      write_blocked_=false; // confirmed missing or corrupt, not unavailable
      return main_state==kMissing?probe_error:main_error;
    }
  }
  FILE*fp=fopen(source_path,"rb");if(!fp)return 255;
  struct stat source_info{};
  if(fstat(fileno(fp),&source_info)!=0||!S_ISREG(source_info.st_mode)||source_info.st_size<0||(size_t)source_info.st_size!=source_size){fclose(fp);return 255;}
  if(!network_buffer_guard::Allow(0,source_size*2+(size_t)PARSEBUFSIZE*2,maxPrefsBytes*2+(size_t)PARSEBUFSIZE*2,false)){fclose(fp);return XML_ERROR_NO_MEMORY;}

  parsedata_t &pdata = *pdata_owner;
  parse_init(&pdata);
  pdata.prefs = this;
  pdata.reporter = app;
  pdata.ts = app->ts.get();

  xml_parse_utils::XmlParserOptions options;
  options.start_element = xml::prefs::start;
  options.end_element = xml::prefs::end;
  options.unknown_encoding = xml::book::unknown;
  options.user_data = &pdata;
  xml_parse_utils::XmlParseResult result =
      xml_parse_utils::ParseXmlFileStream(fp, options, PARSEBUFSIZE);
  const bool read_failed=ferror(fp)!=0;const bool close_failed=fclose(fp)!=0;
  if(!result.ok)err=(int)result.error_code;
  else if(read_failed||close_failed||result.bytes_consumed!=source_size)err=255;
  write_blocked_=err!=0;
  // R09B-BOOKVIEW: the stored preference is only active in portrait. Apply it
  // here too, so a prefs file without a <screen> element keeps Book View.
  manga_reader::options().book_view =
      !app->landscape && fixed_layout_book_view;
  manga_reader::options().dual_screen =
      app->landscape && fixed_layout_dual_screen;
  return err;
}

void Prefs::Apply() {
  //! After Read().
  if (swapshoulder) {
    std::swap(app->key.l, app->key.r);
    std::swap(app->key.zl, app->key.zr);
  }
}

reader_custom_bindings::PhysKey Prefs::CtrlBinding(
    reader_custom_bindings::CustomReaderAction action) const {
  switch (action) {
  case reader_custom_bindings::CustomReaderAction::PAGE_NEXT:
    return (reader_custom_bindings::PhysKey)ctrl_page_next;
  case reader_custom_bindings::CustomReaderAction::PAGE_PREV:
    return (reader_custom_bindings::PhysKey)ctrl_page_prev;
  case reader_custom_bindings::CustomReaderAction::SCROLL_NEXT:
    return (reader_custom_bindings::PhysKey)ctrl_scroll_next;
  case reader_custom_bindings::CustomReaderAction::SCROLL_PREV:
    return (reader_custom_bindings::PhysKey)ctrl_scroll_prev;
  case reader_custom_bindings::CustomReaderAction::ZOOM_IN:
    return (reader_custom_bindings::PhysKey)ctrl_zoom_in;
  case reader_custom_bindings::CustomReaderAction::ZOOM_OUT:
    return (reader_custom_bindings::PhysKey)ctrl_zoom_out;
  case reader_custom_bindings::CustomReaderAction::READING_MODE:
    return (reader_custom_bindings::PhysKey)ctrl_reading_mode;
  case reader_custom_bindings::CustomReaderAction::READER_MENU:
    return (reader_custom_bindings::PhysKey)ctrl_reader_menu;
  case reader_custom_bindings::CustomReaderAction::CHAPTER_NEXT:
    return (reader_custom_bindings::PhysKey)ctrl_chapter_next;
  case reader_custom_bindings::CustomReaderAction::CHAPTER_PREV:
    return (reader_custom_bindings::PhysKey)ctrl_chapter_prev;
  case reader_custom_bindings::CustomReaderAction::EXIT_READER:
    return (reader_custom_bindings::PhysKey)ctrl_exit_reader;
  default:
    return reader_custom_bindings::PhysKey::KEY_NONE;
  }
}

void Prefs::SetCtrlBinding(reader_custom_bindings::CustomReaderAction action,
                           reader_custom_bindings::PhysKey key) {
  switch (action) {
  case reader_custom_bindings::CustomReaderAction::PAGE_NEXT:
    ctrl_page_next = (uint8_t)key;
    break;
  case reader_custom_bindings::CustomReaderAction::PAGE_PREV:
    ctrl_page_prev = (uint8_t)key;
    break;
  case reader_custom_bindings::CustomReaderAction::SCROLL_NEXT:
    ctrl_scroll_next = (uint8_t)key;
    break;
  case reader_custom_bindings::CustomReaderAction::SCROLL_PREV:
    ctrl_scroll_prev = (uint8_t)key;
    break;
  case reader_custom_bindings::CustomReaderAction::ZOOM_IN:
    ctrl_zoom_in = (uint8_t)key;
    break;
  case reader_custom_bindings::CustomReaderAction::ZOOM_OUT:
    ctrl_zoom_out = (uint8_t)key;
    break;
  case reader_custom_bindings::CustomReaderAction::READING_MODE:
    ctrl_reading_mode = (uint8_t)key;
    break;
  case reader_custom_bindings::CustomReaderAction::READER_MENU:
    ctrl_reader_menu = (uint8_t)key;
    break;
  case reader_custom_bindings::CustomReaderAction::CHAPTER_NEXT:
    ctrl_chapter_next = (uint8_t)key;
    break;
  case reader_custom_bindings::CustomReaderAction::CHAPTER_PREV:
    ctrl_chapter_prev = (uint8_t)key;
    break;
  case reader_custom_bindings::CustomReaderAction::EXIT_READER:
    ctrl_exit_reader = (uint8_t)key;
    break;
  default:
    break;
  }
  if (app) {
    app->MarkPrefsDirty();
    if (app->prefs)
      app->prefs->RequestWrite();
  }
}

void Prefs::ResetCtrlBindings() {
  ctrl_page_next = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_page_prev = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_scroll_next = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_scroll_prev = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_zoom_in = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_zoom_out = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_reading_mode = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_reader_menu = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_chapter_next = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_chapter_prev = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_exit_reader = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  if (app) {
    app->MarkPrefsDirty();
    if (app->prefs)
      app->prefs->RequestWrite();
  }
}

void Prefs::ClearPendingCurrentBookRestore() {
  pending_current_book_restore = false;
  collecting_pending_current_book = false;
  pending_current_folder.clear();
  pending_current_filename.clear();
  pending_current_position = 0;
  pending_current_mobi_line_wrap_fix = false;
  pending_current_style_font_size = -1;
  pending_current_style_line_spacing = -1;
  pending_current_style_paragraph_spacing = -1;
  pending_current_style_publisher_text_indent = -1;
  pending_current_style_publisher_block_margins = -1;
  pending_current_style_publisher_horizontal_margins = -1;
  pending_current_style_text_align = -1;
  pending_current_bookmarks.clear();
}

void Prefs::SetPendingCurrentBookRestore(
    const char *folder, const char *filename, int position,
    bool mobi_line_wrap_fix, int style_font_size, int style_line_spacing,
    int style_paragraph_spacing,
    int style_publisher_text_indent, int style_publisher_block_margins,
    int style_publisher_horizontal_margins, int style_text_align) {
  pending_current_book_restore = filename && filename[0];
  collecting_pending_current_book = pending_current_book_restore;
  pending_current_folder = folder ? folder : "";
  pending_current_filename = filename ? filename : "";
  pending_current_position = position;
  pending_current_mobi_line_wrap_fix = mobi_line_wrap_fix;
  pending_current_style_font_size = style_font_size;
  pending_current_style_line_spacing = style_line_spacing;
  pending_current_style_paragraph_spacing = style_paragraph_spacing;
  pending_current_style_publisher_text_indent = style_publisher_text_indent;
  pending_current_style_publisher_block_margins =
      style_publisher_block_margins;
  pending_current_style_publisher_horizontal_margins =
      style_publisher_horizontal_margins;
  pending_current_style_text_align = style_text_align;
  pending_current_bookmarks.clear();
}

void Prefs::AddPendingCurrentBookBookmark(uint16_t page) {
  if (collecting_pending_current_book)
    pending_current_bookmarks.push_back(page);
}

void Prefs::EndPendingCurrentBookRestoreEntry() {
  collecting_pending_current_book = false;
}

bool Prefs::ApplyPendingCurrentBookRestore() {
  if (!pending_current_book_restore || !app)
    return false;

  Book *matched = app->RestoreSavedBookSelection(
      pending_current_folder.c_str(), pending_current_filename.c_str());
  if (!matched) {
    ClearPendingCurrentBookRestore();
    return false;
  }

  matched->SetMobiLineWrapFix(pending_current_mobi_line_wrap_fix);
  matched->SetStyleFontSizeOverride(pending_current_style_font_size);
  matched->SetStyleLineSpacingOverride(pending_current_style_line_spacing);
  matched->SetStyleParagraphSpacingOverride(
      pending_current_style_paragraph_spacing);
  matched->SetStylePublisherTextIndentOverride(
      pending_current_style_publisher_text_indent);
  matched->SetStylePublisherBlockMarginsOverride(
      pending_current_style_publisher_block_margins);
  matched->SetStylePublisherHorizontalMarginsOverride(
      pending_current_style_publisher_horizontal_margins);
  matched->SetStyleTextAlignOverride(pending_current_style_text_align);
  if (pending_current_position)
    matched->SetPosition(pending_current_position - 1);
  // Discovery may already have applied the saved-state map to this Book.
  // Restoration replaces its saved bookmarks instead of appending them twice.
  matched->GetBookmarks().clear();
  for (size_t i = 0; i < pending_current_bookmarks.size(); i++)
    matched->GetBookmarks().push_back(pending_current_bookmarks[i]);

  app->SetCurrentBook(matched);
  app->SetSelectedBook(matched);
  ClearPendingCurrentBookRestore();
  return true;
}

void Prefs::RememberSavedBookState(
    const char *folder, const char *filename, int position,
    bool mobi_line_wrap_fix, int style_font_size, int style_line_spacing,
    int style_paragraph_spacing, int style_publisher_text_indent,
    int style_publisher_block_margins,
    int style_publisher_horizontal_margins, uint32_t last_opened,
    int style_text_align) {
  if (!filename || !filename[0])
    return;
  SavedBookState state;
  state.position = position;
  state.mobi_line_wrap_fix = mobi_line_wrap_fix;
  state.style_font_size = style_font_size;
  state.style_line_spacing = style_line_spacing;
  state.style_paragraph_spacing = style_paragraph_spacing;
  state.style_publisher_text_indent = style_publisher_text_indent;
  state.style_publisher_block_margins = style_publisher_block_margins;
  state.style_publisher_horizontal_margins =
      style_publisher_horizontal_margins;
  state.style_text_align = style_text_align;
  state.last_opened = last_opened;
  ::RememberSavedBookState(&saved_state_by_book_key, folder, filename, state);
}

void Prefs::BeginSavedBookBookmarks(const char *folder, const char *filename) {
  saved_bookmarks_key = MakeSavedBookKey(folder, filename);
}

void Prefs::RememberSavedBookBookmark(uint16_t page) {
  SavedBookStateMap::iterator it =
      saved_state_by_book_key.find(saved_bookmarks_key);
  if (!saved_bookmarks_key.empty() && it != saved_state_by_book_key.end())
    it->second.bookmarks.push_back(page);
}

void Prefs::EndSavedBookBookmarks() { saved_bookmarks_key.clear(); }

void Prefs::RememberSavedLastOpened(const char *folder, const char *filename,
                                    uint32_t last_opened) {
  if (!filename || !filename[0] || last_opened == 0)
    return;
  last_opened_by_book_key[MakeSavedBookKey(folder, filename)] = last_opened;
}

void Prefs::ApplySavedBookState(Book *book) const {
  if (!book)
    return;
  const std::string book_key = MakeSavedBookKey(book->GetFolderName(), book->GetFileName());
  const auto state_it =
      saved_state_by_book_key.find(book_key);
  if (state_it != saved_state_by_book_key.end()) {
    const SavedBookState &state = state_it->second;
    book->SetMobiLineWrapFix(state.mobi_line_wrap_fix);
    book->SetStyleFontSizeOverride(state.style_font_size);
    book->SetStyleLineSpacingOverride(state.style_line_spacing);
    book->SetStyleParagraphSpacingOverride(state.style_paragraph_spacing);
    book->SetStylePublisherTextIndentOverride(state.style_publisher_text_indent);
    book->SetStylePublisherBlockMarginsOverride(
        state.style_publisher_block_margins);
    book->SetStylePublisherHorizontalMarginsOverride(
        state.style_publisher_horizontal_margins);
    book->SetStyleTextAlignOverride(state.style_text_align);
    if (state.position > 0)
      book->SetPosition(state.position - 1);
    if (state.last_opened > 0)
      book->SetLastOpenedTime(state.last_opened);
    for (size_t i = 0; i < state.bookmarks.size(); i++)
      book->GetBookmarks().push_back(state.bookmarks[i]);
  }

  const auto it =
      last_opened_by_book_key.find(book_key);
  if (it != last_opened_by_book_key.end())
    book->SetLastOpenedTime(it->second);
}

//! Coalesce rapid settings changes; normal exit still writes immediately.
void Prefs::RequestWrite() {
  write_pending = true;
  write_due_ms = osGetTime() + 2000;
}

bool Prefs::FlushPendingWrite(bool force) {
  if (!write_pending || (!force && osGetTime() < write_due_ms))
    return false;
  Write();
  return true;
}

//! Write settings to a temporary file, then replace the current preferences.
//! \return 0 on success, 255 on failure.
static void Appendf(std::string *out, const char *fmt, ...) {
  char stack[512];
  va_list ap;
  va_start(ap, fmt);
  va_list copy;
  va_copy(copy, ap);
  const int n = vsnprintf(stack, sizeof(stack), fmt, ap);
  va_end(ap);
  if (n >= 0 && (size_t)n < sizeof(stack)) {
    out->append(stack, (size_t)n);
  } else if (n >= 0) {
    std::string big((size_t)n + 1, '\0');
    vsnprintf(&big[0], big.size(), fmt, copy);
    out->append(big.data(), (size_t)n);
  }
  va_end(copy);
}

int Prefs::Write() {
  if(write_blocked_){write_pending=false;return 255;}
  const uint64_t write_start = osGetTime();
  // Failed writes remain pending, but retries must not stall every frame.
  write_pending = true;
  write_due_ms = write_start + 5000;
  Text *ts = app ? app->ts.get() : nullptr;

  // Serialize only when rendering/network workers can retain a spare heap.
  // Count conservatively before copying visible book state or allocating the
  // XML output. An unavailable budget is transient: retain dirty settings and
  // never rotate the existing primary/backup until a later retry succeeds.
  constexpr size_t kMaxXml = 8u * 1024u * 1024u;
  constexpr size_t kScratch = 128u * 1024u;
  size_t estimate = 4096;
  auto add = [&](size_t count, size_t factor) {
    if (count > (kMaxXml - estimate) / factor) return false;
    estimate += count * factor;
    return true;
  };
  auto budget = [&]() {
    const size_t peak = std::max(estimate, last_committed.size());
    return peak <= kMaxXml &&
        network_buffer_guard::Allow(0, peak * 4 + kScratch,
                                    kMaxXml * 4 + kScratch, false);
  };
  if (!app || !budget() ||
      !add(last_seen_version.size(), 6) ||
      !add(font_dir_pref.size(), 6) ||
      !add(book_dir_pref.size(), 6)) return 255;
  for (const auto &entry : saved_state_by_book_key) {
    if (!add(1, 512) || !add(entry.first.size(), 6) ||
        !add(entry.second.bookmarks.size(), 64)) return 255;
  }
  for (int i = 0; i < app->BookCount(); ++i) {
    Book *book = app->books[i];
    if (!book || book->IsBrowserFolder()) continue;
    if (!add(1, 512) ||
        !add(strlen(book->GetFileName()), 6) ||
        !add(strlen(book->GetFolderName()), 6) ||
        !add(book->GetBookmarks().size(), 64)) return 255;
  }
  if (!budget()) return 255;
  if (ts) {
    const u8 styles[] = {TEXT_STYLE_REGULAR, TEXT_STYLE_BOLD,
        TEXT_STYLE_ITALIC, TEXT_STYLE_BOLDITALIC, TEXT_STYLE_BROWSER,
        TEXT_STYLE_MONO, TEXT_STYLE_MONO_BOLD, TEXT_STYLE_MONO_ITALIC,
        TEXT_STYLE_MONO_BOLDITALIC};
    for (u8 style : styles)
      if (!add(ts->GetFontFile(style).size(), 6)) return 255;
    for (int i = 0; i < 4; ++i)
      if (!add(ts->GetFallbackFontFile(i).size(), 6)) return 255;
  }
  if (!budget()) return 255;

  std::string out;
  out.reserve(std::min(kMaxXml, last_committed.size() + 256));
#ifdef DSLIBRIS_DEBUG
  uint64_t log_ms = 0, prepare_ms = 0;
  uint64_t prepare_begin = 0;
  const uint64_t write_open_done = osGetTime();
#endif
  Appendf(&out, "<dslibris format=\"2\">\n");
  Appendf(&out,
      "<option swapshoulder=\"%d\" time24h=\"%d\" showTimeRemaining=\"%d\" browserView=\"%s\" fixedLayoutRtl=\"%d\" fixedLayoutWideTopScreen=\"%d\" bookView=\"%d\" dualScreen=\"%d\" circlePadPageTurn=\"%d\" librarySortMode=\"%d\" disableEbookImages=\"%d\" controlsPortrait=\"%d\" controlsLandscape=\"%d\" dimScreensMin=\"%d\" screensOffMin=\"%d\" lastSeenVersion=\"%s\" ctrlPageNext=\"%d\" ctrlPagePrev=\"%d\" ctrlScrollNext=\"%d\" ctrlScrollPrev=\"%d\" ctrlZoomIn=\"%d\" ctrlZoomOut=\"%d\" ctrlReadingMode=\"%d\" ctrlReaderMenu=\"%d\" ctrlChapterNext=\"%d\" ctrlChapterPrev=\"%d\" ctrlExitReader=\"%d\" />\n",
          swapshoulder, time24h,
      show_time_remaining ? 1 : 0,
          browser_view_utils::ToPrefValue(browser_view_mode),
          fixed_layout_rtl ? 1 : 0,
          fixed_layout_wide_top_screen ? 1 : 0,
          // R09B-BOOKVIEW: persist the user's choice, not the temporary
          // runtime flag (a landscape layout must not erase the preference).
          fixed_layout_book_view ? 1 : 0,
          fixed_layout_dual_screen ? 1 : 0,
          circle_pad_page_turn ? 1 : 0,
          static_cast<int>(library_sort_mode),
          disable_ebook_images ? 1 : 0,
          (int)control_scheme_portrait,
          (int)control_scheme_landscape,
          (int)dim_screens_min,
          (int)screens_off_min,
          XmlEscapeAttr(last_seen_version.c_str()).c_str(),
          (int)ctrl_page_next, (int)ctrl_page_prev,
          (int)ctrl_scroll_next, (int)ctrl_scroll_prev,
          (int)ctrl_zoom_in, (int)ctrl_zoom_out,
          (int)ctrl_reading_mode, (int)ctrl_reader_menu,
          (int)ctrl_chapter_next, (int)ctrl_chapter_prev,
          (int)ctrl_exit_reader);
  Appendf(&out,
          "\t<screen colorMode=\"%d\" flip=\"%d\" landscape=\"%d\" />\n",
          ts ? ts->GetColorMode() : 0,
          app && orientation_utils::IsTurnedRight(app->portrait_orientation)
              ? 1
              : 0,
          app && (manga_reader::options().workScoped?manga_reader::options().savedLandscape:app->landscape) ? 1 : 0);
  Appendf(&out,
          "\t<margin top=\"%d\" left=\"%d\" bottom=\"%d\" right=\"%d\" />\n",
          ts ? ts->margin.top : 0, ts ? ts->margin.left : 0,
          ts ? ts->margin.bottom : 0, ts ? ts->margin.right : 0);

#ifdef DSLIBRIS_DEBUG
  prepare_begin = osGetTime();
#endif
  const std::string font_regular =
      XmlEscapeAttr(ts ? ts->GetFontFile(TEXT_STYLE_REGULAR).c_str() : "");
  const std::string font_bold =
      XmlEscapeAttr(ts ? ts->GetFontFile(TEXT_STYLE_BOLD).c_str() : "");
  const std::string font_italic =
      XmlEscapeAttr(ts ? ts->GetFontFile(TEXT_STYLE_ITALIC).c_str() : "");
  const std::string font_bolditalic =
      XmlEscapeAttr(ts ? ts->GetFontFile(TEXT_STYLE_BOLDITALIC).c_str() : "");
  const std::string font_browser =
      XmlEscapeAttr(ts ? ts->GetFontFile(TEXT_STYLE_BROWSER).c_str() : "");
  const std::string font_mono =
      XmlEscapeAttr(ts ? ts->GetFontFile(TEXT_STYLE_MONO).c_str() : "");
  const std::string font_mono_bold =
      XmlEscapeAttr(ts ? ts->GetFontFile(TEXT_STYLE_MONO_BOLD).c_str() : "");
  const std::string font_mono_italic =
      XmlEscapeAttr(ts ? ts->GetFontFile(TEXT_STYLE_MONO_ITALIC).c_str() : "");
  const std::string font_mono_bolditalic =
      XmlEscapeAttr(ts ? ts->GetFontFile(TEXT_STYLE_MONO_BOLDITALIC).c_str() : "");
  const std::string fallback1 =
      XmlEscapeAttr(ts ? ts->GetFallbackFontFile(0).c_str() : "");
  const std::string fallback2 =
      XmlEscapeAttr(ts ? ts->GetFallbackFontFile(1).c_str() : "");
  const std::string fallback3 =
      XmlEscapeAttr(ts ? ts->GetFallbackFontFile(2).c_str() : "");
  const std::string fallback4 =
      XmlEscapeAttr(ts ? ts->GetFallbackFontFile(3).c_str() : "");

#ifdef DSLIBRIS_DEBUG
  prepare_ms += osGetTime() - prepare_begin;
#endif

  // Only folders the user configured are persisted, never auto-chosen ones.
  const std::string font_path_attr =
      font_dir_pref.empty()
          ? std::string()
          : " path=\"" + XmlEscapeAttr(font_dir_pref.c_str()) + "\"";
  const std::string book_path_attr =
      book_dir_pref.empty()
          ? std::string()
          : " path=\"" + XmlEscapeAttr(book_dir_pref.c_str()) + "\"";
  Appendf(&out,
          "\t<font size=\"%d\" %s=\"%s\" %s=\"%s\" %s=\"%s\" "
          "%s=\"%s\" %s=\"%s\" %s=\"%s\" %s=\"%s\" %s=\"%s\" "
          "%s=\"%s\" fallback1=\"%s\" "
          "fallback2=\"%s\" fallback3=\"%s\" fallback4=\"%s\"%s />\n",
          app ? app->reader_layout.font_size : (ts ? ts->GetPixelSize() : 12),
          font_config_utils::FontPrefAttrForStyle(TEXT_STYLE_REGULAR),
          font_regular.c_str(),
          font_config_utils::FontPrefAttrForStyle(TEXT_STYLE_BOLD),
          font_bold.c_str(),
          font_config_utils::FontPrefAttrForStyle(TEXT_STYLE_ITALIC),
          font_italic.c_str(),
          font_config_utils::FontPrefAttrForStyle(TEXT_STYLE_BOLDITALIC),
          font_bolditalic.c_str(),
          font_config_utils::FontPrefAttrForStyle(TEXT_STYLE_BROWSER),
          font_browser.c_str(),
          font_config_utils::FontPrefAttrForStyle(TEXT_STYLE_MONO),
          font_mono.c_str(),
          font_config_utils::FontPrefAttrForStyle(TEXT_STYLE_MONO_BOLD),
          font_mono_bold.c_str(),
          font_config_utils::FontPrefAttrForStyle(TEXT_STYLE_MONO_ITALIC),
          font_mono_italic.c_str(),
          font_config_utils::FontPrefAttrForStyle(TEXT_STYLE_MONO_BOLDITALIC),
          font_mono_bolditalic.c_str(), fallback1.c_str(), fallback2.c_str(),
          fallback3.c_str(), fallback4.c_str(), font_path_attr.c_str());
  Appendf(&out,
          "\t<paragraph indent=\"%d\" spacing=\"%d\" lineSpacing=\"%d\" publisherTextIndent=\"%d\" publisherBlockMargins=\"%d\" publisherHorizontalMargins=\"%d\" textAlign=\"%d\" hyphenation=\"%d\" />\n",
          app->reader_layout.paragraph_indent, app->reader_layout.paragraph_spacing, app->reader_layout.line_spacing,
          app->reader_layout.publisher_text_indent ? 1 : 0,
          app->reader_layout.publisher_block_margins ? 1 : 0,
          app->reader_layout.publisher_horizontal_margins ? 1 : 0,
          app->reader_layout.text_align_mode,
          app->reader_layout.hyphenation ? 1 : 0);
  Appendf(&out, "\t<books reopen=\"%d\"%s>\n", app->reopen,
          book_path_attr.c_str());

  // Merge the visible folder into the complete state loaded from disk. Browser
  // navigation replaces app->books, so serializing that vector directly would
  // erase progress for every folder that is not currently visible.
#ifdef DSLIBRIS_DEBUG
  prepare_begin = osGetTime();
#endif
  std::string current_book_key;
  for (int i = 0; i < app->BookCount(); i++) {
    Book *book = app->books[i];
    if (!book || book->IsBrowserFolder())
      continue;
    SavedBookState state;
    state.position = book->GetPosition() + 1;
    state.mobi_line_wrap_fix = book->GetMobiLineWrapFix();
    state.style_font_size = book->GetStyleFontSizeOverride();
    state.style_line_spacing = book->GetStyleLineSpacingOverride();
    state.style_paragraph_spacing = book->GetStyleParagraphSpacingOverride();
    state.style_publisher_text_indent =
        book->GetStylePublisherTextIndentOverride();
    state.style_publisher_block_margins =
        book->GetStylePublisherBlockMarginsOverride();
    state.style_publisher_horizontal_margins =
        book->GetStylePublisherHorizontalMarginsOverride();
    state.style_text_align = book->GetStyleTextAlignOverride();
    state.last_opened = book->GetLastOpenedTime();
    const std::list<u16> &bookmarks = book->GetBookmarks();
    for (std::list<u16>::const_iterator j = bookmarks.begin();
         j != bookmarks.end(); ++j)
      state.bookmarks.push_back(*j);
    ::RememberSavedBookState(&saved_state_by_book_key, book->GetFolderName(),
                             book->GetFileName(), state);
    if (app->GetCurrentBook() == book)
      current_book_key =
          MakeSavedBookKey(book->GetFolderName(), book->GetFileName());
  }

#ifdef DSLIBRIS_DEBUG
  prepare_ms += osGetTime() - prepare_begin;
#endif

  for (SavedBookStateMap::const_iterator it = saved_state_by_book_key.begin();
       it != saved_state_by_book_key.end(); ++it) {
#ifdef DSLIBRIS_DEBUG
    prepare_begin = osGetTime();
#endif
    std::string folder;
    std::string filename;
    if (!SplitSavedBookKey(it->first, &folder, &filename))
      continue;
    const SavedBookState &state = it->second;
    const std::string escaped_filename = XmlEscapeAttr(filename.c_str());
    const std::string escaped_folder = XmlEscapeAttr(folder.c_str());
#ifdef DSLIBRIS_DEBUG
    prepare_ms += osGetTime() - prepare_begin;
#endif
    Appendf(&out, "\t\t<book file=\"%s\" folder=\"%s\" page=\"%d\"",
            escaped_filename.c_str(), escaped_folder.c_str(),
            state.position);
    // Only persist the override when enabled so old prefs stay readable.
    if (state.mobi_line_wrap_fix)
      Appendf(&out, " mobiLineWrapFix=\"1\"");
    if (state.style_font_size >= 0)
      Appendf(&out, " fontSize=\"%d\"", state.style_font_size);
    if (state.style_line_spacing >= 0)
      Appendf(&out, " lineSpacing=\"%d\"", state.style_line_spacing);
    if (state.style_paragraph_spacing >= 0)
      Appendf(&out, " paragraphSpacing=\"%d\"", state.style_paragraph_spacing);
    if (state.style_publisher_text_indent >= 0)
      Appendf(&out, " publisherTextIndent=\"%d\"",
              state.style_publisher_text_indent);
    if (state.style_publisher_block_margins >= 0)
      Appendf(&out, " publisherBlockMargins=\"%d\"",
              state.style_publisher_block_margins);
    // Persist inherit (-1) too: absence means an old combined-margin setting.
    Appendf(&out, " publisherHorizontalMargins=\"%d\"",
            state.style_publisher_horizontal_margins);
    if (state.style_text_align >= 0)
      Appendf(&out, " textAlign=\"%d\"", state.style_text_align);
    if (state.last_opened > 0) {
      Appendf(&out, " lastOpened=\"%lu\"", (unsigned long)state.last_opened);
#if RECENT_BOOKS_TRACE
#ifdef DSLIBRIS_DEBUG
      const uint64_t log_begin = osGetTime();
#endif
      DBG_LOGF(app, "recently-opened: write lastOpened=%lu for \"%s\"",
               (unsigned long)state.last_opened, filename.c_str());
#ifdef DSLIBRIS_DEBUG
      log_ms += osGetTime() - log_begin;
#endif
#endif
    }
    if (it->first == current_book_key)
      Appendf(&out, " current=\"1\"");
#ifdef DSLIBRIS_DEBUG
    if (it->first == current_book_key) {
      const uint64_t log_begin = osGetTime();
      DBG_LOGF(app,
               "PROGRESS write current book=%s page=%d",
               filename.c_str(), state.position);
      log_ms += osGetTime() - log_begin;
    }
#endif
    Appendf(&out, ">\n");
    for (size_t j = 0; j < state.bookmarks.size(); ++j) {
      Appendf(&out, "\t\t\t<bookmark page=\"%d\" word=\"%d\" />\n",
              state.bookmarks[j] + 1, 0);
    }

    Appendf(&out, "\t\t</book>\n");
  }

  Appendf(&out, "\t</books>\n");

  Appendf(&out, "</dslibris>\n");
  Appendf(&out, "\n");
  if (out.size() > kMaxXml) return 255;
#ifdef DSLIBRIS_DEBUG
  const long serialized_bytes = (long)out.size();
  const uint64_t write_body_done = osGetTime();
#endif
  bool ok = true;
  bool skipped = false;
  if (have_last_committed && out == last_committed) {
    skipped = true;
  } else {
    const uint64_t commit_begin = osGetTime();
    // Damaged copies are moved aside before anything replaces them.
    if (main_quarantine_ &&
        MoveAside(paths::GetPrefsFile(), paths::GetPrefsCorruptFile()))
      main_quarantine_ = false;
    if (backup_quarantine_ &&
        MoveAside(paths::GetPrefsBackupFile(),
                  paths::GetPrefsBackupCorruptFile()))
      backup_quarantine_ = false;
    if (main_quarantine_ || backup_quarantine_) {
      ok = false;
    } else if (main_corrupt_ && remove(paths::GetPrefsFile().c_str()) != 0 &&
               errno != ENOENT) {
      // Dropping the invalid main file makes CommitBytes keep the good backup.
      ok = false;
    } else {
      ok = prefs_file_utils::CommitBytes(
          out.data(), out.size(), paths::GetPrefsFile(),
          paths::GetPrefsTempFile(), paths::GetPrefsSpareFile(),
          paths::GetPrefsBackupFile());
    }
    sd_space_monitor::NoteWrite(osGetTime() - commit_begin);
    if (ok) {
      main_corrupt_ = false;
      last_committed.swap(out);
      have_last_committed = true;
    }
  }
  (void)skipped;
  write_pending = !ok;
  if (!ok)
    write_due_ms = osGetTime() + 5000;
#ifdef DSLIBRIS_DEBUG
  const uint64_t write_done = osGetTime();
  if (skipped)
    DBG_LOGF(app, "PREFS write skipped unchanged bytes=%u",
             (unsigned)last_committed.size());
  DBG_LOGF(app, "TIMING: prefs_write ms=%llu ok=%u books=%u open_ms=%llu body_ms=%llu commit_ms=%llu",
           (unsigned long long)(write_done - write_start), ok ? 1u : 0u,
           (unsigned)saved_state_by_book_key.size(),
           (unsigned long long)(write_open_done - write_start),
           (unsigned long long)(write_body_done - write_open_done),
           (unsigned long long)(write_done - write_body_done));
#endif
#ifdef DSLIBRIS_DEBUG
  DBG_LOGF(app,
           "PREFS IO bytes=%ld prepare_ms=%llu format_stdio_ms=%llu log_ms=%llu "
           "commit_ms=%llu buffer=16384",
           serialized_bytes, (unsigned long long)prepare_ms,
           (unsigned long long)(write_body_done - write_open_done - log_ms - prepare_ms),
           (unsigned long long)log_ms,
           (unsigned long long)(write_done - write_body_done));
#endif
  return ok ? 0 : 255;
}

void Prefs::Init() {
  font_dir_pref.clear();
  book_dir_pref.clear();
  main_corrupt_ = false;
  main_quarantine_ = false;
  backup_quarantine_ = false;
  write_pending = false;
  write_blocked_ = false;
  have_last_committed = false;
  last_committed.clear();
  write_due_ms = 0;
  modtime = 0; // fill this in with gettimeofday()
  swapshoulder = false;
  time24h = true;
  show_time_remaining = false;
  browser_view_mode = BROWSER_VIEW_GALLERY;
  fixed_layout_rtl = false;
  fixed_layout_wide_top_screen = false;
  fixed_layout_book_view = false;
  fixed_layout_dual_screen = false;
  circle_pad_page_turn = true;
  disable_ebook_images = false;
  control_scheme_portrait = CONTROL_SCHEME_DEFAULT;
  control_scheme_landscape = CONTROL_SCHEME_DEFAULT;
  ctrl_page_next = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_page_prev = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_scroll_next = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_scroll_prev = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_zoom_in = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_zoom_out = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_reading_mode = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_reader_menu = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_chapter_next = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_chapter_prev = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  ctrl_exit_reader = (uint8_t)reader_custom_bindings::PhysKey::KEY_NONE;
  dim_screens_min = 3;
  screens_off_min = 10;
  last_seen_version.clear();
  library_sort_mode = LIBRARY_SORT_TITLE;
  last_opened_by_book_key.clear();
  saved_state_by_book_key.clear();
  ClearPendingCurrentBookRestore();
}

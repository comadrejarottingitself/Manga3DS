#include "reader/reader_custom_bindings.h"
#include "manga_translations.h"

namespace reader_custom_bindings {

using m3::locale::Lang;

static Lang LabelLang(int lang) {
  return lang == 5 ? Lang::It : lang == 3 ? Lang::Fr : lang == 4 ? Lang::PtBr : lang == 2 ? Lang::Ru : lang == 1 ? Lang::En : Lang::Es;
}

static const char *T(int lang, const char *es) {
  return m3::locale::TranslateCStr(LabelLang(lang), es);
}

// lang: 0 = Spanish, 1 = English, 2 = Russian, 3 = French, 4 = Brazilian Portuguese, 5 = Italian.
const char *ActionLabel(CustomReaderAction action, int lang) {
  switch (action) {
  case CustomReaderAction::PAGE_NEXT:
    return T(lang, "Pagina siguiente");
  case CustomReaderAction::PAGE_PREV:
    return T(lang, "Pagina anterior");
  case CustomReaderAction::SCROLL_NEXT:
    return T(lang, "Desplazar adelante");
  case CustomReaderAction::SCROLL_PREV:
    return T(lang, "Desplazar atras");
  case CustomReaderAction::ZOOM_IN:
    return T(lang, "Zoom +");
  case CustomReaderAction::ZOOM_OUT:
    return T(lang, "Zoom -");
  case CustomReaderAction::READING_MODE:
    return T(lang, "Modo de lectura");
  case CustomReaderAction::READER_MENU:
    return T(lang, "Menu del lector");
  case CustomReaderAction::CHAPTER_NEXT:
    return T(lang, "Capitulo siguiente");
  case CustomReaderAction::CHAPTER_PREV:
    return T(lang, "Capitulo anterior");
  case CustomReaderAction::EXIT_READER:
    return T(lang, "Salir del lector");
  default:
    return "";
  }
}

const char *PhysKeyName(PhysKey key, int lang) {
  switch (key) {
  case PhysKey::KEY_A:
    return "A";
  case PhysKey::KEY_B:
    return "B";
  case PhysKey::KEY_X:
    return "X";
  case PhysKey::KEY_Y:
    return "Y";
  case PhysKey::KEY_L:
    return "L";
  case PhysKey::KEY_R:
    return "R";
  case PhysKey::KEY_ZL:
    return "ZL";
  case PhysKey::KEY_ZR:
    return "ZR";
  case PhysKey::KEY_START:
    return "START";
  case PhysKey::KEY_SELECT:
    return "SELECT";
  case PhysKey::KEY_DUP:
    return T(lang, "Cruceta arriba");
  case PhysKey::KEY_DDOWN:
    return T(lang, "Cruceta abajo");
  case PhysKey::KEY_DLEFT:
    return T(lang, "Cruceta izq.");
  case PhysKey::KEY_DRIGHT:
    return T(lang, "Cruceta der.");
  case PhysKey::KEY_CPAD_UP:
    return T(lang, "Circle Pad arriba");
  case PhysKey::KEY_CPAD_DOWN:
    return T(lang, "Circle Pad abajo");
  case PhysKey::KEY_CPAD_LEFT:
    return T(lang, "Circle Pad izq.");
  case PhysKey::KEY_CPAD_RIGHT:
    return T(lang, "Circle Pad der.");
  case PhysKey::KEY_CSTICK_UP:
    return T(lang, "C-Stick arriba");
  case PhysKey::KEY_CSTICK_DOWN:
    return T(lang, "C-Stick abajo");
  case PhysKey::KEY_CSTICK_LEFT:
    return T(lang, "C-Stick izq.");
  case PhysKey::KEY_CSTICK_RIGHT:
    return T(lang, "C-Stick der.");
  default:
    return "";
  }
}

} // namespace reader_custom_bindings

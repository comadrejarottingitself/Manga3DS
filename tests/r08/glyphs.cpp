#include "manga_type.h"
#include "manga_translations.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
using namespace m3::locale;

static int indexFor(unsigned cp) {
  if (cp >= 32 && cp <= 126) return (int)cp - 32;
  return ink::glyphIndex(cp);
}

static int width(const std::string &s, const ink::Font &font) {
  int n = 0;
  size_t i = 0;
  while (i < s.size()) {
    unsigned char c = (unsigned char)s[i];
    unsigned cp;
    if (c < 0x80) { cp = c; i += 1; }
    else if ((c & 0xE0) == 0xC0) { cp = ((c & 0x1F) << 6) | ((unsigned char)s[i + 1] & 0x3F); i += 2; }
    else if ((c & 0xF0) == 0xE0) { cp = ((c & 0x0F) << 12) | (((unsigned char)s[i + 1] & 0x3F) << 6) | ((unsigned char)s[i + 2] & 0x3F); i += 3; }
    else { cp = ((c & 0x07) << 18) | (((unsigned char)s[i + 1] & 0x3F) << 12) | (((unsigned char)s[i + 2] & 0x3F) << 6) | ((unsigned char)s[i + 3] & 0x3F); i += 4; }
    const int g = indexFor(cp);
    assert(g >= 0 && g < 177);
    n += font.advance[g];
  }
  return n;
}

static void checkGlyph(const ink::Font &font, int h, int stride, int g) {
  assert(font.advance[g] > 0 && font.advance[g] <= stride);
  const unsigned char *a = font.alpha + (size_t)g * h * stride;
  bool any = false;
  for (int i = 0; i < h * stride; ++i) if (a[i]) { any = true; break; }
  assert(any);
}

static void checkFont(const ink::Font &font, int h, int stride) {
  for (int cp = 0x0401; cp <= 0x0451; ++cp) {
    if (cp > 0x0401 && cp < 0x0410) continue;
    if (cp > 0x042F && cp < 0x0430) continue;
    if (cp > 0x044F && cp < 0x0451) continue;
    const int g = ink::glyphIndex((unsigned)cp);
    assert(g >= 111 && g <= 176);
    checkGlyph(font, h, stride, g);
  }
}

int main() {
  // Existing Spanish/Latin indices stay intact after appending Cyrillic.
  assert(ink::glyphIndex('A') == 33);
  assert(ink::glyphIndex(0xE1) == 95); // a acute
  assert(ink::glyphIndex(0xE9) == 96); // e acute
  assert(ink::glyphIndex(0xF1) == 101); // n tilde
  assert(ink::glyphIndex(0xD1) == 108); // N tilde
  assert(ink::glyphIndex(0xBF) == 110); // inverted question
  // Cyrillic mapping: Jo, A..Ya, a..ya, jo.
  assert(ink::glyphIndex(0x0401) == 111);
  assert(ink::glyphIndex(0x0410) == 112);
  assert(ink::glyphIndex(0x042F) == 143);
  assert(ink::glyphIndex(0x0430) == 144);
  assert(ink::glyphIndex(0x044F) == 175);
  assert(ink::glyphIndex(0x0451) == 176);
  checkFont(ink::small, 15, 15);
  checkFont(ink::large, 27, 27);
  checkFont(ink::logo, 38, 38);
  // Jo/jo have visible ink in the small and large UI fonts.
  checkGlyph(ink::small, 15, 15, 111);
  checkGlyph(ink::small, 15, 15, 176);
  checkGlyph(ink::large, 27, 27, 111);
  checkGlyph(ink::large, 27, 27, 176);

  // Text dimensions for Russian on the 3DS screens.
  // Tabs: five slots every 59 px, box 54 px; adjacent labels must not overlap.
  const char *tabKeys[5] = {"Inicio", "Buscar", "Historial", "SD", "Ajustes"};
  int tabW[5];
  for (int i = 0; i < 5; ++i) {
    const std::string s = Translate(Lang::Ru, tabKeys[i]);
    tabW[i] = width(s, ink::small);
    assert(tabW[i] <= 54);
    if (i) assert((tabW[i - 1] + tabW[i]) / 2 + 1 <= 59);
  }
  // Top hint lines fit within 380 px (x=20, limit 400).
  const char *hintKeys[] = {
      "A Cambiar   B Inicio   START Salir",
      "L/R Pestanas   X Buscar   A Abrir   B Atras",
      "A Continuar   Y Capitulos   B Atras",
      "L/R 30   X Guardar serie   START Salir",
      "Conexion, busqueda, ficha, capitulos e imagen",
  };
  for (const char *k : hintKeys) assert(width(Translate(Lang::Ru, k), ink::small) <= 380);
  // Settings rows fit the 298 px box (x=24, about 260 px of text).
  assert(width(Translate(Lang::Ru, "Fuente   /   ") + "Авто (LeerCapitulo + InManga)", ink::small) <= 258);
  assert(width(Translate(Lang::Ru, "Logs de prueba   /   ") + "OFF", ink::small) <= 258);
  // Every Russian entry fits one 24-char note line of the pickup dialog.
  size_t count = 0;
  const TextEntry *entries = Entries(count);
  for (size_t i = 0; i < count; ++i) {
    const std::string v = entries[i].ru;
    for (size_t p = 0; p < v.size();) {
      size_t q = p;
      int n = 0;
      while (q < v.size() && n < 44) {
        unsigned char c = (unsigned char)v[q];
        q += c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
        ++n;
      }
      assert(width(v.substr(p, q - p), ink::small) <= 380);
      p = q;
    }
  }
  // Custom-control action labels fit before the binding column (x=150).
  const char *actionKeys[] = {
      "Pagina siguiente", "Pagina anterior", "Desplazar adelante", "Desplazar atras",
      "Modo de lectura", "Menu del lector", "Capitulo siguiente", "Capitulo anterior",
      "Salir del lector", "Zoom +", "Zoom -",
  };
  for (const char *k : actionKeys) assert(width(Translate(Lang::Ru, k), ink::small) <= 145);
  const char *keyKeys[] = {
      "Cruceta arriba", "Cruceta abajo", "Cruceta izq.", "Cruceta der.",
      "Circle Pad arriba", "Circle Pad abajo", "Circle Pad izq.", "Circle Pad der.",
      "C-Stick arriba", "C-Stick abajo", "C-Stick izq.", "C-Stick der.",
      "(predeterminado)",
  };
  for (const char *k : keyKeys) assert(width(Translate(Lang::Ru, k), ink::small) <= 135);

  std::cout << "PASS R08B glyphs: Cyrillic + Jo/jo in 3 fonts, Spanish preserved, text fits\n";
  return 0;
}

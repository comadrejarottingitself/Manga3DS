// R10-MULTIDOWNLOAD host tests: pure header only, no 3DS runtime.
// Built with ASan+UBSan (and TSan) by pruebas-r10.sh.
#include "shared/multidownload_utils.h"
#include "manga_translations.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int failures = 0;
static void expect(bool condition, const char *what) {
  if (!condition) {
    std::printf("FAIL %s\n", what);
    ++failures;
  }
}

int main() {
  using namespace multidownload;

  // Individual selection, deselect and selected count.
  {
    Selection sel;
    sel.Reset(5);
    expect(sel.Total() == 5 && sel.Count() == 0, "fresh selection empty");
    sel.Toggle(1);
    sel.Toggle(3);
    expect(sel.Selected(1) && sel.Selected(3) && sel.Count() == 2,
           "toggle selects two chapters");
    sel.Toggle(1);
    expect(!sel.Selected(1) && sel.Count() == 1, "toggle deselects");
    sel.Toggle(-1);
    sel.Toggle(99);
    expect(sel.Count() == 1, "out-of-range toggle ignored");
    sel.Clear();
    expect(sel.Count() == 0, "clear deselects all");
  }

  // Interval selection, both directions and clamped bounds.
  {
    Selection sel;
    sel.Reset(10);
    sel.SelectRange(2, 5);
    expect(sel.Count() == 4 && sel.Selected(2) && sel.Selected(5) &&
               !sel.Selected(1) && !sel.Selected(6),
           "forward range inclusive");
    sel.Clear();
    sel.SelectRange(7, 4);
    expect(sel.Count() == 4 && sel.Selected(4) && sel.Selected(7) &&
               !sel.Selected(3) && !sel.Selected(8),
           "reverse range inclusive");
    sel.Clear();
    sel.SelectRange(-5, 1);
    expect(sel.Selected(0) && sel.Selected(1) && sel.Count() == 2,
           "range clamps negative start");
    sel.Clear();
    sel.SelectRange(8, 99);
    expect(sel.Selected(8) && sel.Selected(9) && sel.Count() == 2,
           "range clamps oversized end");
    Selection empty;
    empty.Reset(0);
    empty.SelectRange(0, 3);
    expect(empty.Count() == 0, "range on empty list is safe");
  }

  // Select all pending skips downloaded chapters and drops their marks.
  {
    Selection sel;
    sel.Reset(6);
    std::vector<uint8_t> downloaded = {1, 0, 1, 0, 0, 1};
    sel.Toggle(0); // downloaded, selected manually: must be cleared
    sel.Toggle(3);
    sel.SelectAllPending(downloaded);
    expect(sel.Count() == 3 && !sel.Selected(0) && sel.Selected(1) &&
               !sel.Selected(2) && sel.Selected(3) && sel.Selected(4) &&
               !sel.Selected(5),
           "all pending excludes downloaded");
    std::vector<uint8_t> allDone(6, 1);
    sel.SelectAllPending(allDone);
    expect(sel.Count() == 0, "all pending is zero when all downloaded");
    std::vector<uint8_t> noneDone(6, 0);
    sel.SelectAllPending(noneDone);
    expect(sel.Count() == 6, "all pending selects everything when none done");
  }

  // Queue confirmation order, skip downloaded and limit.
  {
    Selection sel;
    sel.Reset(5);
    sel.Toggle(4);
    sel.Toggle(1);
    sel.Toggle(2);
    std::vector<uint8_t> downloaded = {0, 0, 1, 0, 0};
    const std::vector<int> q = BuildQueue(sel, downloaded);
    expect(q.size() == 2 && q[0] == 1 && q[1] == 4,
           "queue keeps list order and skips downloaded");
    const std::vector<int> limited = BuildQueue(sel, downloaded, 1);
    expect(limited.size() == 1 && limited[0] == 1, "queue respects item cap");
    expect(BuildQueue(sel, downloaded, 0).empty(), "zero cap is empty");
    expect(NextPending(sel, downloaded, 0) == 1, "next pending from start");
    expect(NextPending(sel, downloaded, 2) == 4, "next pending continues");
    expect(NextPending(sel, downloaded, 5) == -1, "next pending ends");
    expect(sel.Indices().size() == 3 && sel.Indices()[0] == 1,
           "selected indices remain available");
  }

  // Anchor state used for the two-press interval interaction.
  {
    Selection sel;
    sel.Reset(8);
    sel.SetAnchor(3);
    expect(sel.HasAnchor() && sel.Anchor() == 3, "anchor stored");
    sel.SelectRange(sel.Anchor(), 6);
    sel.ClearAnchor();
    expect(!sel.HasAnchor() && sel.Count() == 4, "interval applied and cleared");
    sel.SetAnchor(-1);
    sel.SetAnchor(20);
    expect(!sel.HasAnchor(), "invalid anchor ignored");
  }

  // SD space policy: reserve plus per-chapter estimate.
  {
    const uint64_t reserve = kSpaceReserveBytes;
    expect(HasSpaceForQueue(reserve, 0), "zero pending always fits reserve");
    expect(HasSpaceForQueue(reserve + kEstimatedChapterBytes, 1),
           "exact space for one chapter passes");
    expect(!HasSpaceForQueue(reserve + kEstimatedChapterBytes - 1, 1),
           "one byte short fails");
    expect(!HasSpaceForQueue(reserve, 1), "reserve alone fails one chapter");
    expect(HasSpaceForChapter(reserve), "reserve satisfies next chapter");
    expect(!HasSpaceForChapter(reserve - 1), "below reserve fails next chapter");
    expect(QueueRequiredBytes(0) == reserve, "required bytes for empty queue");
    expect(QueueRequiredBytes(2) == reserve + 2 * kEstimatedChapterBytes,
           "required bytes estimate grows per chapter");
  }

  // Limited retry policy.
  {
    expect(CanRetryChapter(0, false) && CanRetryChapter(1, false) &&
               CanRetryChapter(2, false),
           "retries allowed until attempt limit");
    expect(!CanRetryChapter(3, false), "chapter retry limit reached");
    expect(!CanRetryChapter(0, true), "cancelled chapter never retries");
    expect(RetryDelayMs(0) == 0 && RetryDelayMs(1) > 0 &&
               RetryDelayMs(2) >= RetryDelayMs(1),
           "retry delay is bounded and grows");
  }

  // Individual + global progress arithmetic.
  {
    expect(GlobalPercent(0, 50, 2) == 25, "global progress half chapter");
    expect(GlobalPercent(1, 50, 2) == 75, "global progress second chapter");
    expect(GlobalPercent(2, 100, 2) == 100, "global progress finished");
    expect(GlobalPercent(0, 0, 0) == 0, "global progress zero total");
    expect(GlobalPercent(-1, 250, 1) == 100, "global progress clamps");
    expect(GlobalPercent(5, 0, 2) == 100, "global progress clamps completed");
  }

  // Queue persistence across all six provider URL shapes.
  {
    std::vector<QueueItem> items = {
        {"https://www.leercapitulo.co/manga/1/test/", "https://www.leercapitulo.co/manga/1/test/cap-1/"},
        {"https://inmanga.com/ver/manga/abc/def", "https://inmanga.com/chapter/chapterId/123"},
        {"https://mangakatana.com/manga/abc.1", "https://mangakatana.com/manga/abc.1/c1/2"},
        {"https://mangapill.com/manga/1/test", "https://mangapill.com/chapters/1-1000/test-chapter-1"},
        {"https://remanga.org/manga/test_1", "https://remanga.org/manga/test_1/ch1/"},
        {"https://mangalib.me/test--1", "https://mangalib.me/test--1/chapter/1"},
    };
    const std::string text = EncodeQueue(items);
    const std::vector<QueueItem> back = DecodeQueue(text);
    expect(back.size() == items.size(), "queue roundtrip size");
    for (size_t i = 0; i < items.size() && i < back.size(); ++i) {
      expect(back[i].parent == items[i].parent &&
                 back[i].chapter == items[i].chapter,
             "queue roundtrip keeps provider urls");
    }
    std::vector<QueueItem> dup = {items[0], items[0], items[1]};
    expect(DecodeQueue(EncodeQueue(dup)).size() == 2,
           "decode drops duplicate queue entries");
  }

  // Invalid/damaged queue data is ignored, never trusted or truncated badly.
  {
    std::vector<QueueItem> bad = {
        {"", "https://x/1"},
        {"http://insecure/1", "https://x/2"},
        {"https://ok/1", "https://x/2\tbad"},
        {"https://ok/1", "https://x/2\nbad"},
        {"https://ok/1", "https://x/2"},
    };
    const std::string text = EncodeQueue(bad);
    const std::vector<QueueItem> back = DecodeQueue(text);
    expect(back.size() == 1 && back[0].parent == "https://ok/1",
           "invalid queue items dropped");
    expect(DecodeQueue("garbage\nno-tab\nhttps://a\t\n").empty(),
           "damaged queue text yields empty queue");
    std::string crlf = "https://ok/1\thttps://x/2\r\n";
    expect(DecodeQueue(crlf).size() == 1, "crlf queue line accepted");
  }

  // Queue cap keeps RAM/log bounded.
  {
    std::vector<QueueItem> many;
    for (int i = 0; i < kMaxQueueItems + 25; ++i) {
      many.push_back({"https://p/" + std::to_string(i),
                      "https://c/" + std::to_string(i)});
    }
    expect(DecodeQueue(EncodeQueue(many)).size() == (size_t)kMaxQueueItems,
           "queue capped at maximum items");
    Selection sel;
    sel.Reset((int)many.size());
    std::vector<uint8_t> none((size_t)many.size(), 0);
    sel.SelectAllPending(none);
    expect(BuildQueue(sel, none).size() == (size_t)kMaxQueueItems,
           "build queue capped at maximum items");
  }

  // New UI strings exist in Spanish, English and Russian.
  {
    using namespace m3::locale;
    const char *keys[] = {
        "Descarga multiple", "Capitulo ", "Hechos: ", "Pendientes: ",
        "Progreso del capitulo", "Progreso total", "Cola de descarga",
        "Actual: ", "Continuar descarga interrumpida", "Reanudar",
        "Descartar", "Sin espacio en la SD para la cola.", "Reintentando",
        "Cola pausada: se puede continuar.", "Cola terminada con errores.",
        "Cola completada.", "Marcados: ", "Varios", "Rango", "Todo", "Nada",
        "Cola secuencial: un capitulo cada vez",
        "Iniciar", "Ningun capitulo seleccionado.",
        "A:Marcar X:Rango SELECT:Todo START:Nada Y:Iniciar B:Cancelar",
        "Toca aqui o B  Cancelar",
    };
    for (const char *key : keys) {
      const std::string es = Translate(Lang::Es, key);
      const std::string en = Translate(Lang::En, key);
      const std::string ru = Translate(Lang::Ru, key);
      expect(es == key, "spanish string is identity");
      expect(!en.empty() && en != key, "english translation exists");
      expect(!ru.empty() && ru != key, "russian translation exists");
      expect(ru.find('\xd0') != std::string::npos ||
                 ru.find('\xd1') != std::string::npos,
             "russian translation uses cyrillic");
    }
  }

  if (failures == 0) {
    std::printf("PASS R10-MULTIDOWNLOAD host tests\n");
    return EXIT_SUCCESS;
  }
  std::printf("FAILURES: %d\n", failures);
  return EXIT_FAILURE;
}

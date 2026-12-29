// R12-PREPARATION: reusable welcome + first-run tutorial state machine.
// Mandatory order when the tutorial runs:
//   1. App language selection
//   2. Mascot appearance
//   3. Welcome text in the selected app language
//   4. Independent reading language selection
//   5. Short interactive tutorial
//   6. Main menu
// The tutorial can be skipped and repeated from Settings. Existing users are
// never forced through it after an update, and it never touches the current
// Manga3DS settings keys (its marker lives in an isolated store).
// Pure header: no 3DS dependencies, C++11 compatible.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string>
#include "pixmap.h" // Color only
#include "sprite_atlas.h" // MascotState

namespace m3 {
namespace visual {

enum class UiLang : uint8_t { Es = 0, En, Ru, Fr, PtBr, It };

enum class TutorialStep : uint8_t {
  AppLanguage = 0,
  MascotAppear,
  Welcome,
  ReadingLanguage,
  Interactive,
  MainMenu,
  Count
};

inline const char *TutorialStepName(TutorialStep s) {
  switch (s) {
  case TutorialStep::AppLanguage: return "app_language";
  case TutorialStep::MascotAppear: return "mascot_appear";
  case TutorialStep::Welcome: return "welcome";
  case TutorialStep::ReadingLanguage: return "reading_language";
  case TutorialStep::Interactive: return "interactive";
  case TutorialStep::MainMenu: return "main_menu";
  default: return "unknown";
  }
}

// Reference welcome text, in the three supported application languages.
static const char *const kWelcomeEs =
    "Ah, un lector nuevo. Pasa. Yo cuido los mangas. "
    "Tú solo tienes que disfrutar de la lectura.";
static const char *const kWelcomeEn =
    "Ah, a new reader. Come in. I take care of the manga. "
    "You only have to enjoy reading.";
static const char *const kWelcomeRu =
    "А, новый читатель. Заходи. Я присматриваю за мангой. "
    "Тебе остаётся только наслаждаться чтением.";

inline const char *WelcomeText(UiLang lang) {
  return lang == UiLang::En ? kWelcomeEn : lang == UiLang::Ru ? kWelcomeRu
     : lang == UiLang::Fr ? "Ah, un nouveau lecteur. Entre. Je veille sur les mangas. Profite de ta lecture."
     : lang == UiLang::PtBr ? "Ah, um novo leitor. Entre. Eu cuido dos mangás. Você só precisa aproveitar a leitura."
     : lang == UiLang::It ? "Ah, un nuovo lettore. Entra. Io mi occupo dei manga. Tu goditi la lettura." : kWelcomeEs;
}

struct TutorialStrings {
  const char *selectLanguageTitle;
  const char *selectReadingTitle;
  const char *continueLabel;
  const char *skipLabel;
  const char *backLabel;
  const char *appearHint;
  const char *doneHint;
  const char *interactiveTitle;
  const char *prompts[4];
  int promptCount;
};

inline TutorialStrings StringsFor(UiLang lang) {
  TutorialStrings s;
  if (lang == UiLang::En) {
    s.selectLanguageTitle = "Application language";
    s.selectReadingTitle = "Reading language";
    s.continueLabel = "A  Continue";
    s.skipLabel = "X  Skip tutorial";
    s.backLabel = "B  Back";
    s.appearHint = "A  Continue";
    s.doneHint = "A  Enter the main menu";
    s.interactiveTitle = "Quick tour";
    s.promptCount = 4;
    s.prompts[0] = "Use the cross pad to move through the list.";
    s.prompts[1] = "Press L or R to change tabs.";
    s.prompts[2] = "Press X to search for a manga.";
    s.prompts[3] = "Open Settings to change the language or replay this tour.";
  } else if (lang == UiLang::Ru) {
    s.selectLanguageTitle = "Язык приложения";
    s.selectReadingTitle = "Язык чтения";
    s.continueLabel = "A  Далее";
    s.skipLabel = "X  Пропустить";
    s.backLabel = "B  Назад";
    s.appearHint = "A  Далее";
    s.doneHint = "A  Войти в главное меню";
    s.interactiveTitle = "Короткий тур";
    s.promptCount = 4;
    s.prompts[0] = "Перемещайтесь по списку крестовиной.";
    s.prompts[1] = "Нажмите L или R, чтобы сменить вкладку.";
    s.prompts[2] = "Нажмите X, чтобы найти мангу.";
    s.prompts[3] = "Откройте настройки, чтобы сменить язык или повторить тур.";

  } else if (lang == UiLang::Fr) {
    s.selectLanguageTitle = "Langue de l'application";
    s.selectReadingTitle = "Langue de lecture";
    s.continueLabel = "A Continuer";
    s.skipLabel = "X Passer le tutoriel";
    s.backLabel = "B Retour";
    s.appearHint = "A Continuer";
    s.doneHint = "A Ouvrir le menu principal";
    s.interactiveTitle = "Tour rapide";
    s.promptCount = 4;
    s.prompts[0] = "Utilise la croix pour parcourir la liste.";
    s.prompts[1] = "L ou R change d'onglet.";
    s.prompts[2] = "X recherche un manga.";
    s.prompts[3] = "Paramètres : change la langue ou revois le tutoriel.";
  } else if (lang == UiLang::PtBr) {
    s.selectLanguageTitle = "Idioma do aplicativo";
    s.selectReadingTitle = "Idioma de leitura";
    s.continueLabel = "A Continuar";
    s.skipLabel = "X Pular tutorial";
    s.backLabel = "B Voltar";
    s.appearHint = "A Continuar";
    s.doneHint = "A Abrir menu principal";
    s.interactiveTitle = "Tour rápido";
    s.promptCount = 4;
    s.prompts[0] = "Use o direcional para navegar pela lista.";
    s.prompts[1] = "Aperte L ou R para mudar de aba.";
    s.prompts[2] = "Aperte X para buscar um mangá.";
    s.prompts[3] = "Configurações: altere o idioma ou repita o tutorial.";
  } else if (lang == UiLang::It) {
    s.selectLanguageTitle = "Lingua dell'applicazione";
    s.selectReadingTitle = "Lingua di lettura";
    s.continueLabel = "A Continua";
    s.skipLabel = "X Salta tutorial";
    s.backLabel = "B Indietro";
    s.appearHint = "A Continua";
    s.doneHint = "A Apri il menu principale";
    s.interactiveTitle = "Tour rapido";
    s.promptCount = 4;
    s.prompts[0] = "Usa la croce per scorrere la lista.";
    s.prompts[1] = "Premi L o R per cambiare scheda.";
    s.prompts[2] = "Premi X per cercare un manga.";
    s.prompts[3] = "Impostazioni: cambia lingua o ripeti il tutorial.";
  } else {
    s.selectLanguageTitle = "Idioma de la aplicación";
    s.selectReadingTitle = "Idioma de lectura";
    s.continueLabel = "A  Continuar";
    s.skipLabel = "X  Omitir tutorial";
    s.backLabel = "B  Atrás";
    s.appearHint = "A  Continuar";
    s.doneHint = "A  Entrar al menú principal";
    s.interactiveTitle = "Recorrido breve";
    s.promptCount = 4;
    s.prompts[0] = "Usa la cruceta para moverte por la lista.";
    s.prompts[1] = "Pulsa L o R para cambiar de pestaña.";
    s.prompts[2] = "Pulsa X para buscar un manga.";
    s.prompts[3] = "Abre Ajustes para cambiar el idioma o repetir este recorrido.";
  }
  return s;
}

inline const char *LangLabel(UiLang lang) {
  return lang == UiLang::En ? "English" : lang == UiLang::Ru ? "Русский"
 : lang == UiLang::Fr ? "Français" : lang == UiLang::PtBr ? "Português (Brasil)" : lang == UiLang::It ? "Italiano" : "Español";
}
inline const char *LangCode(UiLang lang) {
  return lang == UiLang::En ? "en" : lang == UiLang::Ru ? "ru" : lang == UiLang::Fr ? "fr" : lang == UiLang::PtBr ? "pt-br" : lang == UiLang::It ? "it" : "es";
}

// UTF-8 helpers (Cyrillic safe).
inline size_t Utf8Length(const std::string &s) {
  size_t n = 0;
  for (size_t i = 0; i < s.size(); ++i)
    if (((unsigned char)s[i] & 0xC0) != 0x80) ++n;
  return n;
}
inline std::string Utf8Prefix(const std::string &s, size_t count) {
  if (count == 0) return std::string();
  size_t i = 0, n = 0;
  while (i < s.size() && n < count) {
    unsigned char c = (unsigned char)s[i];
    size_t adv = c < 0x80 ? 1 : ((c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4));
    i += adv;
    if (i > s.size()) i = s.size();
    ++n;
  }
  return s.substr(0, i);
}

// Isolated persistence record (never uses existing Manga3DS keys).
struct TutorialStore {
  bool completed;
  int version;
  bool skipped;
  TutorialStore() : completed(false), version(1), skipped(false) {}
};

inline std::string FormatTutorialStore(const TutorialStore &s) {
  std::string out;
  out += "tutorial_done=";
  out += s.completed ? "1" : "0";
  out += "\ntutorial_skipped=";
  out += s.skipped ? "1" : "0";
  out += "\ntutorial_version=";
  out += std::to_string(s.version);
  out += "\n";
  return out;
}

inline bool ParseTutorialStore(const std::string &text, TutorialStore &out) {
  TutorialStore tmp;
  bool any = false;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(pos, end - pos);
    pos = end + 1;
    if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq);
    const std::string v = line.substr(eq + 1);
    any = true;
    if (k == "tutorial_done") tmp.completed = (v == "1" || v == "true");
    else if (k == "tutorial_skipped") tmp.skipped = (v == "1" || v == "true");
    else if (k == "tutorial_version") tmp.version = atoi(v.c_str());
  }
  out = tmp;
  return any;
}

// Fresh users run the tutorial only when the feature is enabled, the user
// has no existing data, and the tutorial was not finished/skipped before.
inline bool ShouldRunTutorial(bool featureEnabled, bool newUser,
                              bool existingUserData,
                              const TutorialStore &store) {
  return featureEnabled && newUser && !existingUserData && !store.completed;
}

class TutorialMachine {
 public:
  TutorialMachine()
      : active_(false), uiLang_(UiLang::Es), readingLang_(UiLang::Es),
        step_(TutorialStep::MainMenu), readingChosen_(false),
        stepStartMs_(0), charsPerSecond_(42), revealed_(0),
        interactiveIndex_(0), skipped_(false), completed_(false),
        allowSkip_(true), manualReveal_(false) {}

  // Starts the machine. If the tutorial must not run (feature disabled,
  // existing user or already completed), Active() stays false and no step
  // blocks the main menu.
  bool Start(uint32_t nowMs, bool featureEnabled, bool newUser,
             bool existingData, const TutorialStore &store) {
    active_ = ShouldRunTutorial(featureEnabled, newUser, existingData, store);
    skipped_ = false;
    completed_ = store.completed;
    allowSkip_ = true;
    manualReveal_ = false;
    if (!active_) {
      step_ = TutorialStep::MainMenu;
      return false;
    }
    step_ = TutorialStep::AppLanguage;
    readingChosen_ = false;
    readingLang_ = UiLang::Es;
    interactiveIndex_ = 0;
    stepStartMs_ = nowMs;
    revealed_ = 0;
    return true;
  }

  // Manual restart from Settings (repeat tutorial). Keeps the current
  // languages as defaults.
  void Restart(uint32_t nowMs, UiLang appLang, UiLang readingLang) {
    active_ = true;
    step_ = TutorialStep::AppLanguage;
    uiLang_ = appLang;
    readingLang_ = readingLang;
    readingChosen_ = false;
    interactiveIndex_ = 0;
    stepStartMs_ = nowMs;
    revealed_ = 0;
    skipped_ = false;
    completed_ = false;
  }

  bool Active() const { return active_; }
  TutorialStep Step() const { return step_; }
  UiLang AppLanguage() const { return uiLang_; }
  UiLang ReadingLanguage() const { return readingLang_; }
  bool ReadingLanguageChosen() const { return readingChosen_; }
  bool Skipped() const { return skipped_; }
  bool Completed() const { return completed_; }
  bool CanSkip() const { return active_ && allowSkip_; }
  void SetAllowSkip(bool on) { allowSkip_ = on; }
  void SetCharsPerSecond(int cps) {
    charsPerSecond_ = cps < 1 ? 1 : (cps > 500 ? 500 : cps);
  }
  int CharsPerSecond() const { return charsPerSecond_; }
  int InteractiveIndex() const { return interactiveIndex_; }
  TutorialStrings Strings() const { return StringsFor(uiLang_); }

  // Step 1: application language. Always first in the mandatory order.
  bool ChooseAppLanguage(UiLang lang, uint32_t nowMs) {
    if (!active_ || step_ != TutorialStep::AppLanguage) return false;
    uiLang_ = lang;
    readingLang_ = lang; // default proposal; changed independently later
    EnterStep(TutorialStep::MascotAppear, nowMs);
    return true;
  }

  // Step 2: mascot appearance finished (or skipped by A).
  bool NotifyMascotAppeared(uint32_t nowMs) {
    if (!active_ || step_ != TutorialStep::MascotAppear) return false;
    EnterStep(TutorialStep::Welcome, nowMs);
    return true;
  }

  // Step 4: reading language, independent from the app language.
  bool ChooseReadingLanguage(UiLang lang, uint32_t nowMs) {
    if (!active_ || step_ != TutorialStep::ReadingLanguage) return false;
    if (step_ != TutorialStep::ReadingLanguage) return false;
    readingLang_ = lang;
    readingChosen_ = true;
    interactiveIndex_ = 0;
    EnterStep(TutorialStep::Interactive, nowMs);
    return true;
  }

  // Step 5: interactive tutorial advance (manual). If the text is still
  // being revealed, the first press completes it; the next press moves on.
  bool Advance(uint32_t nowMs) {
    if (!active_) return false;
    switch (step_) {
    case TutorialStep::AppLanguage:
    case TutorialStep::ReadingLanguage:
      return false; // requires an explicit language choice
    case TutorialStep::MascotAppear:
      return NotifyMascotAppeared(nowMs);
    case TutorialStep::Welcome:
      if (!TextComplete(nowMs)) {
        manualReveal_ = true;
        return false; // first press reveals the full text
      }
      EnterStep(TutorialStep::ReadingLanguage, nowMs);
      return true;
    case TutorialStep::Interactive: {
      if (!TextComplete(nowMs)) {
        manualReveal_ = true;
        return false;
      }
      const int count = Strings().promptCount;
      if (interactiveIndex_ + 1 < count) {
        ++interactiveIndex_;
        stepStartMs_ = nowMs;
        manualReveal_ = false;
        revealed_ = 0;
        return true;
      }
      Finish(false);
      return true;
    }
    case TutorialStep::MainMenu:
    case TutorialStep::Count:
    default:
      return false;
    }
  }

  // Skipping is always available except after completion. Skipping counts
  // as a completed tutorial for persistence purposes (it is not shown again
  // automatically) but Skipped() is recorded separately.
  void Skip() {
    if (!active_ || !allowSkip_) return;
    Finish(true);
  }

  // Advances progressive text. Time driven, does not block input and does
  // not allocate per frame.
  void Update(uint32_t nowMs) {
    if (!active_) return;
    const std::string full = CurrentFullText();
    const size_t total = Utf8Length(full);
    const int cps = charsPerSecond_;
    if (manualReveal_) {
      revealed_ = total;
      return;
    }
    const uint32_t elapsed = nowMs >= stepStartMs_ ? nowMs - stepStartMs_ : 0;
    uint64_t n = ((uint64_t)elapsed * (uint64_t)cps) / 1000u;
    if (n > total) n = total;
    revealed_ = (size_t)n;
  }

  size_t RevealedCount(uint32_t nowMs) {
    Update(nowMs);
    return revealed_;
  }

  // Fully revealed text of the current step (empty for non-text steps).
  std::string CurrentFullText() const {
    if (step_ == TutorialStep::Welcome) return std::string(WelcomeText(uiLang_));
    if (step_ == TutorialStep::Interactive) {
      const TutorialStrings &s = StringsFor(uiLang_);
      if (interactiveIndex_ >= 0 && interactiveIndex_ < s.promptCount)
        return std::string(s.prompts[interactiveIndex_]);
      return std::string();
    }
    return std::string();
  }

  // Progressive visible prefix for rendering.
  std::string VisibleText(uint32_t nowMs) {
    Update(nowMs);
    return Utf8Prefix(CurrentFullText(), revealed_);
  }

  bool TextComplete(uint32_t nowMs) {
    Update(nowMs);
    return revealed_ >= Utf8Length(CurrentFullText());
  }

  // Mascot animation associated with the current tutorial step.
  MascotState MascotCue() const {
    switch (step_) {
    case TutorialStep::AppLanguage: return MascotState::Point;
    case TutorialStep::MascotAppear: return MascotState::Appear;
    case TutorialStep::Welcome: return MascotState::Talk;
    case TutorialStep::ReadingLanguage: return MascotState::Point;
    case TutorialStep::Interactive:
      switch (interactiveIndex_) {
      case 0: return MascotState::Point;
      case 1: return MascotState::Talk;
      case 2: return MascotState::Read;
      default: return MascotState::Greet;
      }
    case TutorialStep::MainMenu:
    default:
      return MascotState::Breathe;
    }
  }

 private:
  void EnterStep(TutorialStep next, uint32_t nowMs) {
    step_ = next;
    stepStartMs_ = nowMs;
    revealed_ = 0;
    manualReveal_ = false;
  }
  void Finish(bool skipped) {
    active_ = false;
    completed_ = true;
    skipped_ = skipped;
    step_ = TutorialStep::MainMenu;
    revealed_ = 0;
  }

  bool active_;
  UiLang uiLang_;
  UiLang readingLang_;
  TutorialStep step_;
  bool readingChosen_;
  uint32_t stepStartMs_;
  int charsPerSecond_;
  size_t revealed_;
  int interactiveIndex_;
  bool skipped_;
  bool completed_;
  bool allowSkip_;
  bool manualReveal_;
};

} // namespace visual
} // namespace m3

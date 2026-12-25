#include "client/ui/frame.h"

#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/tooltip.h>

#include <algorithm>

#include "client/core/orders.h"
#include "client/core/texts.h"
#include "client/ui/game_pages.h"
#include "engine/save.h"

namespace general::ui {

std::string MainFrame::dataPath(const std::string& name) {
  wxString folder;
  if (!wxGetEnv("GENERAL_DATA", &folder)) folder = wxStandardPaths::Get().GetUserDataDir();
  wxFileName::Mkdir(folder, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
  return u(folder + wxFileName::GetPathSeparator() + w(name));
}

MainFrame::MainFrame() : settings(dataPath("settings.txt")), hall(dataPath("hall-of-fame.txt")) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Create(nullptr, wxID_ANY, "");
  try {
    if (const auto scripts = w(dataPath("scripts")); wxFileName::DirExists(scripts)) library.addFolder(u(scripts));
  } catch (const std::exception& e) {
    tell(this, e.what());
  }
  if (settings.text("language", "").empty()) {
    const auto system = wxLocale::GetLanguageInfo(wxLocale::GetSystemLanguage());
    settings.set("language", system != nullptr && system->CanonicalName.StartsWith("ru") ? "ru" : "en");
  }
  applySettings();
  SetMinClientSize(FromDIP(wxSize(980, 690)));
  SetClientSize(FromDIP(wxSize(settings.number("width", 1040), settings.number("height", 740))));
  Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
    if (page_ != nullptr) page_->SetSize(GetClientSize());
    e.Skip();
  });
  Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) {
    if (e.CanVeto() && session && !mayLeave()) return e.Veto();
    if (session && !session->isOver()) autosave();
    if (!IsMaximized() && !IsIconized()) {
      settings.set("width", ToDIP(GetClientSize()).x);
      settings.set("height", ToDIP(GetClientSize()).y);
    }
    settings.write();
    Destroy();
  });
  Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
    if (e.GetKeyCode() == WXK_F1) showHelp(helpTopic);
    else if (e.GetKeyCode() == 'S' && e.CmdDown() && session && session->current != 0) saveGame();
    else e.Skip();
  });
  showStart();
  Centre();
}

void MainFrame::applySettings() {
  Texts::get().use(settings.text("language", "en"));
  wxTheApp->SetAppDisplayName(w(tr("title")));
  SetTitle(w(tr("title")));
  wxToolTip::Enable(settings.flag("hints", true));
}

std::string MainFrame::computerScript() const {
  const auto name = settings.text("ai", "advanced");
  return library.find(name) != nullptr ? name : "advanced";
}

Rules MainFrame::rules() const {
  Rules r;
  r.dieAfterMove = settings.flag("die_after_move", true);
  r.populationToWinner = settings.flag("population_to_winner", false);
  return r;
}

void MainFrame::showPage(wxWindow* page) {
  auto* old = page_;
  if (dynamic_cast<HallPage*>(page) != nullptr) helpTopic = "score";
  else if (dynamic_cast<GamePage*>(page) == nullptr) helpTopic = "start";
  page_ = page;
  page->SetSize(GetClientSize());
  page->Layout();
  page->Show();
  if (old != nullptr) old->Destroy();
  page->SetFocus();
}

void MainFrame::showStart() { showPage(new StartPage(*this)); }
void MainFrame::showNewGame() { showPage(new NewGamePage(*this)); }
void MainFrame::showCountryChoice(const GameSetup& setup) { showPage(new CountryPage(*this, setup)); }
void MainFrame::showGame() { showPage(makeGamePage(*this)); }
void MainFrame::showHall(int place) { showPage(new HallPage(*this, place)); }

void MainFrame::showBack() {
  if (!session) showStart();
  else if (session->isOver()) showGameOver();
  else showGame();
}

void MainFrame::showOptions() { showPage(new OptionsPage(*this, [this] { showBack(); })); }

void MainFrame::showGraphs() {
  if (session) GraphDialog(this, session->state).ShowModal();
}

void MainFrame::showHelp(const std::string& topic) { HelpDialog(this, topic).ShowModal(); }
void MainFrame::showGameOver() { showPage(new GameOverPage(*this)); }

void MainFrame::startGame(GameState state) {
  session = std::make_unique<Session>(std::move(state));
  autosave();
  showTurn();
}

void MainFrame::showTurn(bool handover) {
  if (session->isOver()) return showGameOver();
  const bool alone = session->humansLeft() == 1;
  if (handover && !(alone && settings.flag("skip_ready", true))) showPage(new ReadyPage(*this));
  else showGame();
}

void MainFrame::endTurn() {
  const auto step = [&] {
    const wxBusyCursor busy;
    return session->endTurn(library);
  }();
  if (step == Session::Step::NextPlayer) return showTurn();
  if (!session->scriptErrors.empty()) tell(this, tr("error.script", session->scriptErrors.front()));
  if (step == Session::Step::GameOver) {
    wxRemoveFile(w(dataPath("autosave.general")));
    const int place = hall.add(session->state);
    showGameOver();
    if (place >= 0) tell(this, tr("over.record", place + 1));
    return;
  }
  autosave();
  for (int c : session->fallenHumans()) tell(this, tr("over.fallen", session->state.country(c).ruler, countryName(session->state, c)));
  showTurn();
}

void MainFrame::autosave() {
  // Expert games count every save, so nothing is saved behind the player's back.
  if (session->state.difficulty == Difficulty::Expert) return;
  try {
    session->saveFile(dataPath("autosave.general"));
  } catch (const SaveError& e) {
    tell(this, tr("error.save", e.what()));
  }
}

bool MainFrame::canContinue() const { return wxFileExists(w(dataPath("autosave.general"))); }
void MainFrame::continueGame() { loadFrom(dataPath("autosave.general")); }

wxString MainFrame::gamesFolder() const {
  const auto last = w(settings.text("folder", ""));
  return wxDirExists(last) ? last : wxStandardPaths::Get().GetDocumentsDir();
}

bool MainFrame::saveGame() {
  const auto& s = session->state;
  wxFileDialog dialog(this, w(tr("game.save")), gamesFolder(),
                      w(countryName(s, session->current) + " " + tr("year", s.year) + ".general"), w(tr("files.games")) + " (*.general)|*.general",
                      wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (dialog.ShowModal() != wxID_OK) return false;
  settings.set("folder", u(dialog.GetDirectory()));
  auto path = dialog.GetPath();
  if (!path.Lower().EndsWith(".general")) {
    path += ".general";
    if (wxFileExists(path) && !ask(this, tr("ask.overwrite", u(path)))) return false;
  }
  ++session->state.saves;
  try {
    session->saveFile(u(path));
    return true;
  } catch (const SaveError& e) {
    --session->state.saves;
    tell(this, tr("error.save", e.what()));
    return false;
  }
}

void MainFrame::loadGame() {
  wxFileDialog dialog(this, w(tr("start.load")), gamesFolder(), "", w(tr("files.games")) + " (*.general)|*.general", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
  if (dialog.ShowModal() != wxID_OK) return;
  settings.set("folder", u(dialog.GetDirectory()));
  loadFrom(u(dialog.GetPath()));
}

void MainFrame::loadFrom(const std::string& path) {
  try {
    session = std::make_unique<Session>(Session::loadFile(path));
  } catch (const std::exception& e) {
    return tell(this, tr("error.load", e.what()));
  }
  showTurn();
}

bool MainFrame::mayLeave() {
  if (session->isOver()) return true;
  if (settings.flag("save_on_exit", false) && session->current != 0) return saveGame() || ask(this, tr("game.leave.unsaved"));
  return ask(this, tr("game.leave"));
}

void MainFrame::leaveGame() {
  if (!mayLeave()) return;
  // What was ordered this year is kept in the automatic save.
  if (!session->isOver()) autosave();
  session.reset();
  showStart();
}

}  // namespace general::ui

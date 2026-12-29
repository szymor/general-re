#include "client/ui/frame.h"

#include <wx/display.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/tooltip.h>

#include <algorithm>

#include "client/core/files.h"
#include "client/core/orders.h"
#include "client/core/texts.h"
#include "client/ui/game_pages.h"
#include "client/ui/network_pages.h"
#include "engine/save.h"

namespace general::ui {

std::string MainFrame::dataPath(const std::string& name) {
  wxString folder;
  if (!wxGetEnv("GENERAL_DATA", &folder)) folder = wxStandardPaths::Get().GetUserDataDir();
  wxFileName::Mkdir(folder, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
  return u(folder + wxFileName::GetPathSeparator() + w(name));
}

MainFrame::MainFrame() : settings(dataPath("settings.txt")), hall(dataPath("hall-of-fame.txt")), music(musicFiles(musicFolders())) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Create(nullptr, wxID_ANY, "");
  // On macOS the icon belongs to the program's folder, not to its windows.
#ifndef __WXMAC__
  if (const auto picture = embeddedPicture("appicon"); picture.IsOk()) {
    wxIconBundle icons;
    for (int size : {16, 24, 32, 48, 64, 128, 256}) {
      wxIcon icon;
      icon.CopyFromBitmap(wxBitmap(size == picture.GetWidth() ? picture : picture.Scale(size, size, wxIMAGE_QUALITY_HIGH)));
      icons.AddIcon(icon);
    }
    SetIcons(icons);
  }
#endif
  try {
    if (const auto scripts = w(dataPath("scripts")); wxFileName::DirExists(scripts)) library.addFolder(u(scripts));
  } catch (const std::exception& e) {
    tell(this, e.what());
  }
  if (settings.text("language", "").empty()) {
    const auto system = wxLocale::GetLanguageInfo(wxLocale::GetSystemLanguage());
    std::string language = "en";
    for (const auto& known : Texts::languages())
      if (system != nullptr && system->CanonicalName.StartsWith(known)) language = known;
    settings.set("language", language);
  }
  applySettings();
  SetMinClientSize(FromDIP(wxSize(980, 690)));
  MapView::flat = settings.flag("map_flat", false);
  MapView::onFlat = [this](bool flat) { settings.set("map_flat", flat); };
  SetClientSize(FromDIP(wxSize(settings.number("width", 1040), settings.number("height", 740))));
  Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
    if (page_ != nullptr) page_->SetSize(GetClientSize());
    e.Skip();
  });
  Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) {
    if (e.CanVeto() && session && !mayLeave()) return e.Veto();
    if (network) leaveNetwork();
    else if (session && !session->isOver()) autosave();
    if (!IsMaximized() && !IsIconized()) {
      settings.set("width", ToDIP(GetClientSize()).x);
      settings.set("height", ToDIP(GetClientSize()).y);
    }
    settings.write();
    Destroy();
  });
  Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
    if (e.GetKeyCode() == WXK_F1) showHelp(helpTopic);
    else if (e.GetKeyCode() == 'S' && e.CmdDown() && session && !isNetworkGame() && session->current != 0) saveGame();
    else if ((e.GetKeyCode() == WXK_RETURN || e.GetKeyCode() == WXK_NUMPAD_ENTER) && e.CmdDown() && session) {
      // A key held down must not run through several years.
      const auto now = wxGetUTCTimeMillis();
      const bool again = now - lastTurnKey_ < 700;
      lastTurnKey_ = now;
      if (auto* game = dynamic_cast<GamePage*>(page_); game != nullptr && !again && !isModal())
        CallAfter([this, game] { if (page_ == game) game->next(); });
    } else if (auto* game = dynamic_cast<GamePage*>(page_); game != nullptr && e.CmdDown() && e.GetKeyCode() >= '1' && e.GetKeyCode() <= '9') {
      game->go(e.GetKeyCode() - '1');
    } else e.Skip();
  });
  // News from the server waits while something is open that would not survive a new page: a
  // dialog, a menu or a slider being moved. The connection itself does not depend on this.
  networkTimer_.Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
    if (network && !isModal() && wxWindow::GetCapture() == nullptr) network->process();
  });
  networkTimer_.Start(50);
  Bind(wxEVT_ACTIVATE, [this](wxActivateEvent& e) {
    e.Skip();
    if (!e.GetActive() || !focusLater_ || page_ == nullptr) return;
    focusLater_ = false;
    page_->SetFocus();
  });
  applyMusic();
  showStart();
  // Small screens: the title bar must stay within reach, between menus and task bars.
  const int screen = wxDisplay::GetFromWindow(this);
  const auto area = wxDisplay(screen == wxNOT_FOUND ? 0u : static_cast<unsigned>(screen)).GetClientArea();
  auto size = GetSize();
  size.DecTo(area.GetSize());
  SetSize(size);
  Centre();
  const auto place = GetPosition();
  Move(std::max(place.x, area.x), std::max(place.y, area.y));
}

std::vector<std::string> MainFrame::musicFolders() {
  const auto& paths = wxStandardPaths::Get();
  const auto slash = wxFileName::GetPathSeparator();
  return {dataPath("music"), u(wxFileName(paths.GetExecutablePath()).GetPath() + slash + "music"), u(paths.GetResourcesDir() + slash + "music")};
}

void MainFrame::applyMusic() { music.set(settings.flag("music", true), std::clamp(settings.number("music_volume", 50), 0, 100)); }

void MainFrame::applySettings() {
  Texts::get().use(settings.text("language", "en"));
  wxTheApp->SetAppDisplayName(w(tr("title")));
  SetTitle(w(tr("title")));
  wxToolTip::Enable(settings.flag("hints", true));
}

std::string MainFrame::computerScript() const {
  const auto name = settings.text("ai", "advanced");
  return library.offers(name) ? name : "advanced";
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
  // A new year must not pull the window in front of what the player is doing meanwhile.
  focusLater_ = !IsActive();
  if (!focusLater_) page->SetFocus();
}

void MainFrame::showStart() { showPage(new StartPage(*this)); }
void MainFrame::showNewGame() { showPage(new NewGamePage(*this)); }
void MainFrame::showCountryChoice(const GameSetup& setup) { showPage(new CountryPage(*this, setup)); }
void MainFrame::showGame() { showPage(makeGamePage(*this)); }
void MainFrame::showHall(int place) { showPage(new HallPage(*this, place)); }

void MainFrame::showBack() {
  if (network && network->stage() >= NetworkClient::Stage::Waiting) return showNetwork();
  if (!session) showStart();
  else if (session->isOver()) showGameOver();
  else showGame();
}

void MainFrame::showOptions() { showPage(new OptionsPage(*this, [this] { showBack(); })); }

void MainFrame::showGameOptions() {
  const auto before = Texts::get().language();
  GameOptionsDialog(*this).ShowModal();
  settings.write();
  applySettings();
  if (before != Texts::get().language()) showBack();
}

void MainFrame::showGraphs() {
  if (session) GraphDialog(this, session->state).ShowModal();
}

void MainFrame::showHelp(const std::string& topic) { HelpDialog(this, topic).ShowModal(); }
void MainFrame::showGameOver() { showPage(new GameOverPage(*this)); }

void MainFrame::showFallen(std::vector<int> countries, std::function<void()> next) {
  if (countries.empty()) return next();
  const int country = countries.front();
  countries.erase(countries.begin());
  showPage(new FallenPage(*this, country, [this, countries, next] { showFallen(countries, next); }));
}

void MainFrame::startGame(GameState state) {
  session = std::make_shared<Session>(std::move(state));
  turnMark = {};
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
  if (isNetworkGame()) return network->endTurn(!network->hasFinished());
  const int humans = session->humansLeft();
  const auto step = [&] {
    const wxBusyCursor busy;
    return session->endTurn(library);
  }();
  if (step == Session::Step::NextPlayer) return showTurn();
  if (!session->scriptErrors.empty()) tell(this, tr("error.script", session->scriptErrors.front()));
  if (step == Session::Step::GameOver) {
    wxRemoveFile(w(dataPath("autosave.general")));
    const int place = hall.add(session->state);
    // A single player sees everything on the last page.
    return showFallen(humans > 1 ? session->fallenHumans() : std::vector<int>{}, [this, place] {
      showGameOver();
      if (place >= 0) tell(this, tr("over.record", place + 1));
    });
  }
  autosave();
  showFallen(session->fallenHumans(), [this] { showTurn(); });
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
    session = std::make_shared<Session>(Session::loadFile(path));
    turnMark = {};
  } catch (const std::exception& e) {
    return tell(this, tr("error.load", e.what()));
  }
  showTurn();
}

bool MainFrame::mayLeave() {
  if (isNetworkGame()) return network->stage() == NetworkClient::Stage::Over || !session->state.country(session->current).alive || ask(this, tr("net.leave.game"));
  if (session->isOver()) return true;
  if (settings.flag("save_on_exit", false) && session->current != 0) return saveGame() || ask(this, tr("game.leave.unsaved"));
  return ask(this, tr("game.leave"));
}

void MainFrame::leaveGame() {
  if (isNetworkGame()) return leaveRoom();
  if (!mayLeave()) return;
  // What was ordered this year is kept in the automatic save.
  if (!session->isOver()) autosave();
  session.reset();
  showStart();
}

// --- Network ---

void MainFrame::showConnect(const std::string& note) {
  if (!network) {
    network = std::make_unique<NetworkClient>();
    network->onChange = [this](NetworkClient::Change c) { networkChanged(c); };
  }
  showPage(makeConnectPage(*this, note));
}

void MainFrame::showRoomOptions(bool newRoom) { showPage(makeRoomOptionsPage(*this, newRoom)); }

void MainFrame::showNetwork() {
  using Stage = NetworkClient::Stage;
  switch (network->stage()) {
    case Stage::Offline:
    case Stage::Connecting: return showConnect();
    case Stage::Lobby: return showPage(makeLobbyPage(*this));
    case Stage::Waiting: return showPage(makeWaitingPage(*this));
    case Stage::Playing: return showGame();
    case Stage::Over: return showGameOver();
  }
}

std::string MainFrame::knownFingerprint(const net::Address& address) const {
  return settings.text("server." + address.text(), address.leadsTo(officialServer()) ? officialServer().fingerprint : "");
}

void MainFrame::connectTo(const net::Address& address) { network->connect(address, knownFingerprint(address)); }

std::optional<Ticket> MainFrame::savedTicket() const { return Ticket::parse(settings.text("net.ticket", "")); }

void MainFrame::returnToGame() {
  const auto ticket = savedTicket();
  net::Address address;
  if (!ticket || !net::Address::parse(ticket->address, address)) return;
  network->resume(*ticket, knownFingerprint(address));
  if (auto* view = dynamic_cast<NetworkView*>(page_)) view->changed(NetworkClient::Change::Room);
}

void MainFrame::leaveRoom() {
  if (session && !mayLeave()) return;
  // While the game runs, the ticket in the settings allows the player to come back.
  // Those whose country has fallen have no place to come back to.
  if (network->stage() != NetworkClient::Stage::Playing || (session && !session->state.country(session->current).alive)) settings.set("net.ticket", "");
  session.reset();
  network->leaveRoom();
  showNetwork();
}

void MainFrame::leaveNetwork() {
  if (network->stage() == NetworkClient::Stage::Waiting) settings.set("net.ticket", "");
  if (network->stage() >= NetworkClient::Stage::Waiting) network->leaveRoom();
  if (isNetworkGame()) session.reset();
  network.reset();
  showStart();
}

void MainFrame::networkChanged(NetworkClient::Change change) {
  using Change = NetworkClient::Change;
  using Stage = NetworkClient::Stage;
  const auto forget = [&] { settings.set("net.ticket", ""); };
  const auto reason = [](net::Reason r) { return tr("refused.net." + std::to_string(static_cast<int>(r))); };
  switch (change) {
    case Change::UnknownServer:
      settings.set("server." + network->address().text(), network->serverFingerprint);
      settings.write();
      return;
    case Change::WrongServer: {
      const auto address = network->address();
      const auto ticket = network->ticket();
      // A new version of the program may know a new key of the official server.
      const bool official = address.leadsTo(officialServer()) && network->serverFingerprint == officialServer().fingerprint;
      if (!official && (!address.fingerprint.empty() || !ask(this, tr("net.wrong.server", address.text(), network->serverFingerprint), true)))
        return showConnect(tr("net.wrong.server.note"));
      settings.set("server." + address.text(), network->serverFingerprint);
      settings.write();
      if (ticket) return network->resume(*ticket, network->serverFingerprint);
      return network->connect(address, network->serverFingerprint);
    }
    case Change::Failed: return showConnect(tr("net.failed", network->address().text(), network->error));
    case Change::Connected:
      // Also a fingerprint that came with the address: a ticket contains none.
      if (knownFingerprint(network->address()) != network->serverFingerprint) {
        settings.set("server." + network->address().text(), network->serverFingerprint);
        settings.write();
      }
      return showNetwork();
    case Change::Entered:
      settings.set("net.ticket", network->ticket()->text());
      settings.write();
      if (network->stage() == Stage::Waiting) showNetwork();
      return;
    case Change::NewYear: {
      const bool writing = dynamic_cast<GamePage*>(page_) != nullptr && static_cast<GamePage*>(page_)->isWriting();
      session = network->session;
      if (session->isOver()) return;  // the result follows at once
      const bool fallen = std::any_of(session->events.begin(), session->events.end(), [&](const Event& e) {
        return e.type == EventType::CountryDestroyed && e.other == session->current;
      });
      // Those who still look at the end of their country go on when they want to.
      if (!fallen && dynamic_cast<FallenPage*>(page_) != nullptr) return;
      if (fallen) showFallen({session->current}, [this] { showNetwork(); });
      else showGame();
      if (!IsActive()) RequestUserAttention();
      if (writing && !fallen) static_cast<GamePage*>(page_)->write();
      return;
    }
    case Change::GameOver:
      forget();
      session = network->session;
      return showGameOver();
    case Change::Refused:
      if (network->refusal.request == net::Kind::Rejoin) {
        forget();
        session.reset();
        showNetwork();
      } else if (auto* view = dynamic_cast<NetworkView*>(page_)) {
        view->changed(change);
      }
      return tell(this, reason(network->refusal.reason));
    case Change::Left:
      if (network->reason == net::Reason::Removed || network->reason == net::Reason::RoomClosed) forget();
      session.reset();
      return showConnect(reason(network->reason));
    default:
      if (auto* view = dynamic_cast<NetworkView*>(page_)) view->changed(change);
  }
}

}  // namespace general::ui

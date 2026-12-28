#pragma once
#include <memory>

#include "ai/script_host.h"
#include "client/core/network.h"
#include "client/core/records.h"
#include "client/core/session.h"
#include "client/ui/music.h"
#include "client/ui/theme.h"

namespace general::ui {

// The window. It shows one page at a time and owns everything that outlives a page.
class MainFrame : public wxFrame {
public:
  MainFrame();

  Settings settings;
  HallOfFame hall;
  ScriptLibrary library;
  Music music;
  std::shared_ptr<Session> session;  // in a network game, the client's

  void showStart();
  void showNewGame();
  void showCountryChoice(const GameSetup& setup);
  void startGame(GameState state);
  void showTurn(bool handover = true);  // of the current player
  void showGame();
  void showHall(int place = -1);
  void showOptions();
  void showGameOptions();  // during a game: only what concerns the program
  void showGraphs();
  void showHelp(const std::string& topic = "start");
  std::string helpTopic = "start";  // for F1, set by the page shown
  void showGameOver();
  // A page for each of these countries, then `next`.
  void showFallen(std::vector<int> countries, std::function<void()> next);
  // The clock and the page of a turn survive a new game page, for example after a change of language.
  struct TurnMark { int year = 0, country = 0; long started = 0; int tab = 0; } turnMark;

  void endTurn();
  bool saveGame();  // asks for a file
  void loadGame();
  void continueGame();  // from the automatic save
  bool canContinue() const;
  void leaveGame();
  void applySettings();
  void applyMusic();
  // Playing over a network. `network` exists from the connection page until leaveNetwork().
  std::unique_ptr<NetworkClient> network;
  std::string chatDraft;  // survives a change of page
  bool isNetworkGame() const { return network && session && session == network->session; }
  void showConnect(const std::string& note = {});
  void showRoomOptions(bool newRoom);
  void showNetwork();  // the page that fits the client's stage
  void connectTo(const net::Address& address);
  std::optional<Ticket> savedTicket() const;
  void returnToGame();
  void leaveRoom();
  void leaveNetwork();

  // Computer players of a new game use this script.
  std::string computerScript() const;
  Rules rules() const;

  static std::string dataPath(const std::string& name);
  static std::vector<std::string> musicFolders();  // the player's own first

private:
  void showPage(wxWindow* page);
  void networkChanged(NetworkClient::Change change);
  std::string knownFingerprint(const net::Address& address) const;
  void autosave();
  bool mayLeave();
  wxString gamesFolder() const;
  void loadFrom(const std::string& path);
  void showBack();  // the game if one is running, or the start page
  wxWindow* page_ = nullptr;
  wxTimer networkTimer_;
  wxLongLong lastTurnKey_ = 0;
  bool focusLater_ = false;
};

}  // namespace general::ui

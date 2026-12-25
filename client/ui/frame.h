#pragma once
#include <memory>

#include "ai/script_host.h"
#include "client/core/records.h"
#include "client/core/session.h"
#include "client/ui/theme.h"

namespace general::ui {

// The window. It shows one page at a time and owns everything that outlives a page.
class MainFrame : public wxFrame {
public:
  MainFrame();

  Settings settings;
  HallOfFame hall;
  ScriptLibrary library;
  std::unique_ptr<Session> session;

  void showStart();
  void showNewGame();
  void showCountryChoice(const GameSetup& setup);
  void startGame(GameState state);
  void showTurn(bool handover = true);  // of the current player
  void showGame();
  void showHall(int place = -1);
  void showOptions();
  void showGraphs();
  void showHelp(const std::string& topic = "start");
  std::string helpTopic = "start";  // for F1, set by the page shown
  void showGameOver();

  void endTurn();
  bool saveGame();  // asks for a file
  void loadGame();
  void continueGame();  // from the automatic save
  bool canContinue() const;
  void leaveGame();
  void applySettings();
  // Computer players of a new game use this script.
  std::string computerScript() const;
  Rules rules() const;

  static std::string dataPath(const std::string& name);

private:
  void showPage(wxWindow* page);
  void autosave();
  bool mayLeave();
  wxString gamesFolder() const;
  void loadFrom(const std::string& path);
  void showBack();  // the game if one is running, or the start page
  wxWindow* page_ = nullptr;
};

}  // namespace general::ui

#pragma once
#include "client/ui/network_pages.h"
#include "engine/orders.h"

namespace general::ui {

class GamePage;

// One tab of the game window.
class TabPage : public Page {
public:
  TabPage(wxWindow* parent, GamePage& game) : Page(parent), game_(game) {}
  virtual void refresh() = 0;
  virtual int mostWidth() const { return 1240; }  // 0: as wide as the window

protected:
  GameState& state() const;
  Country& own() const;
  int me() const;
  Player player() const;
  // Sends an order, explains a refusal, and shows the result.
  bool give(const Order& order);
  GamePage& game_;
};

class GamePage : public Page, public NetworkView {
public:
  explicit GamePage(MainFrame& frame);
  MainFrame& frame() const { return frame_; }
  Session& session() const { return *frame_.session; }
  void refresh();  // after an order
  // The focus must not stay on a page that is hidden, or keys would no longer arrive.
  void go(int tab) { tabs_->SetFocus(); tabs_->select(tab); }
  void next() { if (next_->IsEnabled()) finish(); }
  void changed(NetworkClient::Change change) override;
  bool isWriting() const;  // to the other players
  void write();

private:
  void finish();
  bool canPass() const;
  void pass();
  void menu();
  void showTime();
  void showTurn();  // of a network game: who may do what
  MainFrame& frame_;
  Tabs* tabs_;
  std::vector<TabPage*> pages_;
  std::vector<std::string> topics_;
  Company* company_ = nullptr;
  Button *next_, *menu_;
  std::function<void()> fit_;  // the margins beside a page
  Label *year_, *country_, *ruler_, *money_, *levels_, *time_;
  wxTimer timer_;
};

TabPage* makeInformationTab(wxWindow* parent, GamePage& game);
TabPage* makeEconomyTab(wxWindow* parent, GamePage& game);
TabPage* makeScienceTab(wxWindow* parent, GamePage& game);
TabPage* makeBordersTab(wxWindow* parent, GamePage& game);
TabPage* makeGeneralsTab(wxWindow* parent, GamePage& game);
TabPage* makePlayersTab(wxWindow* parent, GamePage& game, Company*& company);

// A field for a number, without the look of a system's own spin control.
class NumberField : public wxTextCtrl {
public:
  NumberField(wxWindow* parent, std::function<void()> changed);
  int value() const;
  void set(int value);

private:
  bool own_ = false;  // changed by the program
};

// "Will be unpaid" in words, empty if all is well.
std::string wageWarning(const GameState& state, int country);
std::string money(int amount);  // $1 234

}  // namespace general::ui

#pragma once
#include "client/core/network.h"
#include "client/ui/pages.h"

namespace general::ui {

// A page that shows something the server may change.
class NetworkView {
public:
  virtual ~NetworkView() = default;
  virtual void changed(NetworkClient::Change change) = 0;
};

// The players and their conversation, in the waiting room and during the game.
class Company : public wxPanel {
public:
  Company(wxWindow* parent, MainFrame& frame);
  void refreshPlayers();
  void refreshChat();
  bool isWriting() const { return entry_->HasFocus(); }
  void write();  // go on with the message that was begun
  int selectedPlayer() const;  // 0: none

private:
  void say();
  MainFrame& frame_;
  Table* players_;
  TextView* chat_;
  wxTextCtrl* entry_;
  std::vector<int> ids_;
};

wxWindow* makeConnectPage(MainFrame& frame, const std::string& note);
wxWindow* makeLobbyPage(MainFrame& frame);
// For a new room, or to change the options of the current one.
wxWindow* makeRoomOptionsPage(MainFrame& frame, bool newRoom);
wxWindow* makeWaitingPage(MainFrame& frame);

std::string clockText(int seconds);  // 1:05

// The server built into the program, with its fingerprint; without a host if there is none.
const net::Address& officialServer();

}  // namespace general::ui

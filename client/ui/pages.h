#pragma once
#include <wx/choice.h>
#include <wx/dialog.h>

#include "client/ui/frame.h"
#include "client/ui/widgets.h"

namespace general::ui {

inline constexpr int kGap = 8;  // between things on a page

// A picture from assets/ that fills a page; what does not fit is cut off.
class PagePicture {
public:
  explicit PagePicture(std::string name, double down = 0.5) : name_(std::move(name)), down_(down) {}
  // Draws the part that starts at offset; false if there is no picture.
  bool draw(wxDC& dc, const wxWindow& page, const wxPoint& offset);

private:
  std::string name_;
  double down_;  // which part to keep when the picture is too high: 0 the top, 1 the bottom
  wxBitmap bitmap_;  // fits size_
  wxSize size_;
};

class StartPage : public Page {
public:
  explicit StartPage(MainFrame& frame);

private:
  void decorate(wxDC& dc) override;
  wxBitmap picture_, title_;  // fit pictureSize_
  wxSize pictureSize_;
};

class NewGamePage : public Page {
public:
  explicit NewGamePage(MainFrame& frame);

private:
  void changed();
  void generate();
  GameSetup setup() const;
  MainFrame& frame_;
  Toggle* levels_[3];
  Toggle *round_, *square_;
  Label *levelText_, *widthText_, *countriesText_, *humansText_, *difficulty_;
  Slider *width_, *countries_, *humans_;
  MapView* map_;
  std::uint32_t seed_ = 0;
};

class CountryPage : public Page {
public:
  CountryPage(MainFrame& frame, const GameSetup& setup);
  void background(wxDC& dc, const wxPoint& offset, const wxSize& size) override;

private:
  void getReady(bool on);  // the screen before each of several people chooses
  void nextPlayer();
  void choose(int country);
  void confirm();
  MainFrame& frame_;
  GameSetup setup_;
  GameState preview_;
  std::size_t humans_;
  std::vector<int> chosen_;
  int country_ = 0;
  Label *title_, *countryName_, *details_;
  wxTextCtrl* name_;
  Button* confirm_;
  MapView* map_;
  bool gettingReady_ = false;
  wxSizer *choice_, *ready_;
  Label* number_;
  Button* go_;
  PagePicture cards_{"cards", 0.15};
};

// Between two players at the same computer.
class ReadyPage : public Page {
public:
  explicit ReadyPage(MainFrame& frame);
  void background(wxDC& dc, const wxPoint& offset, const wxSize& size) override;

private:
  PagePicture map_{"map"};
};

class HallPage : public Page {
public:
  HallPage(MainFrame& frame, int place);
};

class OptionsPage : public Page {
public:
  OptionsPage(MainFrame& frame, std::function<void()> back);

private:
  MainFrame& frame_;
};

// What may be changed while a game is running.
class GameOptionsDialog : public wxDialog {
public:
  explicit GameOptionsDialog(MainFrame& frame);
};

// The end of a game for somebody: red with a skull or blue with a knight, as in the original.
class ResultPage : public Page {
public:
  enum class Mood { Calm, Defeat, Victory };
  explicit ResultPage(MainFrame& frame, Mood mood);
  void background(wxDC& dc, const wxPoint& offset, const wxSize& size) override;

protected:
  struct Words {
    std::string text;
    double size;
    wxColour ink;
    int share;  // of the height
  };
  // The picture and next to it the words.
  wxSizer* result(const std::vector<Words>& words);
  // All battles of the last year, and those in `battles` described. `viewer`: whose are marked, or 0.
  wxSizer* lastBattlesView(const std::shared_ptr<Session>& session, int viewer, const std::vector<Battle>& battles);
  Mood mood_;
};

// For a player whose country has fallen while the game goes on for others.
class FallenPage : public ResultPage {
public:
  FallenPage(MainFrame& frame, int country, std::function<void()> next);
};

class GameOverPage : public ResultPage {
public:
  explicit GameOverPage(MainFrame& frame);
};

class GraphDialog : public wxDialog {
public:
  GraphDialog(wxWindow* parent, const GameState& state);

private:
  void update();
  void savePicture();
  void saveTable();
  const GameState& state_;
  int parameter_ = 0;
  std::vector<bool> shown_;
  std::vector<Button*> parameters_;
  Table* table_;
  Chart* chart_;
};

class HelpDialog : public wxDialog {
public:
  HelpDialog(wxWindow* parent, const std::string& topic);
};

wxWindow* makeGamePage(MainFrame& frame);

wxTextCtrl* textField(wxWindow* parent, const std::string& text);
// Name of a computer player's script.
std::string scriptTitle(const std::string& script);

}  // namespace general::ui

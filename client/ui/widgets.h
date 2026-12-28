#pragma once
#include <functional>
#include <map>
#include <vector>

#include "client/core/report.h"
#include "client/ui/theme.h"

namespace general::ui {

// Base of the controls drawn by the program itself.
class Control : public wxWindow {
public:
  explicit Control(wxWindow* parent, bool focusable = false);
  bool AcceptsFocus() const override { return focusable_ && IsEnabled(); }
  bool Enable(bool enable = true) override;

protected:
  virtual void draw(wxDC& dc, wxGraphicsContext& gc) = 0;
  bool hover_ = false;

private:
  bool focusable_;
};

class Label : public Control {
public:
  enum class Align { Left, Centre, Right };
  Label(wxWindow* parent, const std::string& text, double size = 1.0, bool bold = false, Align align = Align::Left);
  void set(const std::string& text, const wxColour& ink = colour::ink);
  // Wraps to the width given by the layout, without asking for more room.
  void wrap() { wrap_ = true; }
  void framed() { framed_ = true; }
  void middle() { middle_ = true; }  // in the middle of its height
  // Wraps, and uses smaller letters where the text would not fit otherwise.
  void fit() { wrap_ = middle_ = fit_ = true; }

private:
  void draw(wxDC& dc, wxGraphicsContext& gc) override;
  wxSize DoGetBestClientSize() const override;
  wxString text_;
  wxColour ink_ = colour::ink;
  Align align_;
  bool wrap_ = false, framed_ = false, middle_ = false, fit_ = false;
};

// A picture from assets/, as large as its place allows.
class Emblem : public Control {
public:
  Emblem(wxWindow* parent, const std::string& name) : Control(parent), image_(embeddedPicture(name)) {}

private:
  void draw(wxDC& dc, wxGraphicsContext& gc) override;
  wxImage image_;
  wxBitmap bitmap_;  // fits size_
  wxSize size_;
};

class Button : public Control {
public:
  // Main is the one thing to do next on a page. Small is as high as the others, but narrower. Tall has the icon above the text.
  enum class Look { Normal, Menu, Small, Round, Tall, Main };
  int iconSize() const;
  Button(wxWindow* parent, const std::string& label, Icon icon, std::function<void()> action, Look look = Look::Normal);
  void setLabel(const std::string& label);
  void setInk(const wxColour& ink) { ink_ = ink; Refresh(); }
  void setPressed(bool on) { on_ = on; Refresh(); }
  void setMain(bool on) { if (look_ != (on ? Look::Main : Look::Normal)) look_ = on ? Look::Main : Look::Normal, Refresh(); }

private:
  void draw(wxDC& dc, wxGraphicsContext& gc) override;
  wxSize DoGetBestClientSize() const override;
  void run();
  wxString label_;
  Icon icon_;
  std::function<void()> action_;
  Look look_;
  wxColour ink_ = colour::ink;
  bool down_ = false, on_ = false;
};

// A check box, or one of several choices if `radio`.
class Toggle : public Control {
public:
  Toggle(wxWindow* parent, const std::string& label, bool on, bool radio = false, std::function<void()> changed = {});
  bool on() const { return on_; }
  void set(bool on) { on_ = on; Refresh(); }
  void onChange(std::function<void()> changed) { changed_ = std::move(changed); }
  // Of several choices only the chosen one gets the focus, or its frame would look like the choice.
  bool AcceptsFocusFromKeyboard() const override { return (!radio_ || on_) && Control::AcceptsFocusFromKeyboard(); }

private:
  void draw(wxDC& dc, wxGraphicsContext& gc) override;
  wxSize DoGetBestClientSize() const override;
  void flip();
  void step(int by);  // to another choice of the group
  wxString label_;
  bool on_, radio_;
  std::function<void()> changed_;
};

class Slider : public Control {
public:
  Slider(wxWindow* parent, int low, int high, int value, std::function<void()> changed, int step = 1);
  int value() const { return value_; }
  void set(int value);
  void setRange(int low, int high);
  void onChange(std::function<void()> changed) { changed_ = std::move(changed); }

private:
  void draw(wxDC& dc, wxGraphicsContext& gc) override;
  wxSize DoGetBestClientSize() const override { return FromDIP(wxSize(120, 30)); }
  void choose(int value);
  void follow(int x);
  int low_, high_, value_, step_;
  std::function<void()> changed_;
};

class Tabs : public Control {
public:
  Tabs(wxWindow* parent, const std::vector<std::string>& names, std::function<void(int)> chosen);
  void select(int index);
  int selected() const { return selected_; }
  void mark(int index) { marked_ = index; Refresh(); }  // something new there; -1: nothing

private:
  void draw(wxDC& dc, wxGraphicsContext& gc) override;
  wxSize DoGetBestClientSize() const override;
  int tabAt(int x) const;
  std::vector<wxString> names_;
  std::vector<int> ends_;
  std::function<void(int)> chosen_;
  int selected_ = 0, under_ = -1, marked_ = -1;
};

// A vertical bar with a percentage.
class Meter : public Control {
public:
  Meter(wxWindow* parent, const wxColour& ink) : Control(parent), ink_(ink) { SetMinSize(FromDIP(wxSize(46, 60))); }
  // What there is, and what there will be; the difference is drawn lighter.
  void set(int now, int later) { now_ = now; later_ = later; Refresh(); }

private:
  void draw(wxDC& dc, wxGraphicsContext& gc) override;
  wxColour ink_;
  int now_ = 0, later_ = 0;
};

struct TableColumn {
  std::string title;
  int weight = 1;
  bool right = false;
};

struct TableCell {
  std::string text;
  wxColour ink = colour::ink;
  bool bold = false;
  wxColour swatch{};  // filled with this colour if valid
  Icon face = Icon::None;
};

class Table : public wxWindow {
public:
  Table(wxWindow* parent, std::vector<TableColumn> columns, bool header = true);
  void setRows(std::vector<std::vector<TableCell>> rows);
  int selected() const { return selected_; }
  void select(int row);
  void keepSelection(bool keep) { selectable_ = keep; }

  std::function<void(int)> onSelect;
  std::function<void(int row, int column)> onDouble;
  std::function<void(int row)> onMenu;

private:
  void paint();
  int rowHeight() const;
  int headerHeight() const { return header_ ? rowHeight() : 0; }
  int visibleRows() const;
  void scrollTo(int top);
  std::pair<int, int> cellAt(const wxPoint& p) const;
  std::vector<TableColumn> columns_;
  std::vector<std::vector<TableCell>> rows_;
  bool header_, selectable_ = true;
  int selected_ = -1, top_ = 0;
};

// Coloured text that can be scrolled and copied.
class TextView : public wxTextCtrl {
public:
  explicit TextView(wxWindow* parent);
  void setLines(const std::vector<Line>& lines);
};

struct Curve {
  std::vector<double> values;
  wxColour ink;
  bool strong = false;
};

class Chart : public Control {
public:
  explicit Chart(wxWindow* parent, const std::string& title = {}, int firstX = 0) : Control(parent), title_(w(title)), firstX_(firstX) {
    SetMinSize(FromDIP(wxSize(120, 90)));
  }
  void set(const std::string& title, std::vector<Curve> curves) {
    title_ = w(title);
    curves_ = std::move(curves);
    Refresh();
  }
  wxImage picture(const wxSize& size);

private:
  void draw(wxDC& dc, wxGraphicsContext& gc) override;
  void drawInto(wxDC& dc, wxGraphicsContext& gc, const wxSize& size);
  wxString title_;
  int firstX_;
  std::vector<Curve> curves_;
};

// The map. Countries for which `visible` is false are hatched.
class MapView : public Control {
public:
  explicit MapView(wxWindow* parent);
  void show(const GameState& state, std::vector<bool> visible, const std::vector<std::uint8_t>& oldOwners = {});
  void clear();
  void highlight(int country);
  void showNames(bool on);
  bool namesShown() const { return names_; }
  int mapWidth() const { return map_.width; }
  int countries() const { return static_cast<int>(map_.cells.size()) - 1; }
  std::function<void(int)> onClick;
  std::function<void()> onMenu;

private:
  void draw(wxDC& dc, wxGraphicsContext& gc) override;
  void render(int side);
  struct Name { wxString text; double x, y; };
  Map map_;
  std::vector<std::uint8_t> old_;
  std::vector<bool> visible_;
  std::vector<Name> labels_;
  wxBitmap bitmap_;
  int side_ = 0, highlight_ = 0;
  bool names_ = true;
};

}  // namespace general::ui

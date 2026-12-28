#include "client/ui/widgets.h"

#include <wx/dcbuffer.h>
#include <wx/weakref.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>

#include "client/core/orders.h"

namespace general::ui {

Control::Control(wxWindow* parent, bool focusable) : focusable_(focusable) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxNO_BORDER | wxFULL_REPAINT_ON_RESIZE | (focusable ? wxWANTS_CHARS : 0));
  SetFont(font(this));
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    paintBehind(dc, this);
    dc.SetFont(GetFont());
    dc.SetTextForeground(IsEnabled() ? colour::ink : colour::quiet);
    const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    draw(dc, *gc);
  });
  Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent& e) { hover_ = true; Refresh(); e.Skip(); });
  Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& e) { hover_ = false; Refresh(); e.Skip(); });
  if (!focusable) return;
  Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent& e) { Refresh(); e.Skip(); });
  Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) { Refresh(); e.Skip(); });
  // Without this, Tab would stay in controls that want all keys.
  Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
    if (e.GetKeyCode() == WXK_TAB && !e.ControlDown())
      Navigate(e.ShiftDown() ? wxNavigationKeyEvent::IsBackward : wxNavigationKeyEvent::IsForward);
    else
      e.Skip();
  });
}

bool Control::Enable(bool enable) {
  // A control that is switched off keeps the focus, and the keys would no longer arrive anywhere.
  if (!enable && HasFocus()) {
    Navigate();
    if (HasFocus()) wxGetTopLevelParent(this)->SetFocus();
  }
  const bool changed = wxWindow::Enable(enable);
  if (changed) Refresh();
  return changed;
}

// --- Label ---

Label::Label(wxWindow* parent, const std::string& text, double size, bool bold, Align align) : Control(parent), text_(w(text)), align_(align) {
  SetFont(font(this, size, bold));
}

void Label::set(const std::string& text, const wxColour& ink) {
  const auto next = w(text);
  if (next == text_ && ink == ink_) return;
  text_ = next;
  ink_ = ink;
  InvalidateBestSize();
  Refresh();
}

wxSize Label::DoGetBestClientSize() const {
  if (wrap_) return FromDIP(wxSize(60, 20));
  wxClientDC dc(const_cast<Label*>(this));
  dc.SetFont(GetFont());
  auto size = dc.GetMultiLineTextExtent(text_.empty() ? wxString("0") : text_);
  if (framed_) size += FromDIP(wxSize(12, 6));
  return size + FromDIP(wxSize(2, 0));
}

void Label::draw(wxDC& dc, wxGraphicsContext& gc) {
  const auto size = GetClientSize();
  if (framed_) {
    gc.SetPen(colour::line);
    gc.SetBrush(colour::field);
    gc.DrawRectangle(0, 0, size.x - 1, size.y - 1);
    gc.Flush();
  }
  dc.SetTextForeground(IsEnabled() ? ink_ : colour::quiet);
  auto lines = wrap_ ? wrapText(dc, text_, size.x) : wxSplit(text_, '\n', '\0');
  const auto fits = [&] {
    return dc.GetCharHeight() * static_cast<int>(lines.size()) <= size.y &&
           std::all_of(lines.begin(), lines.end(), [&](const wxString& line) { return dc.GetTextExtent(line).x <= size.x; });
  };
  for (double scale = 0.94; fit_ && scale > 0.4 && !fits(); scale -= 0.06) {
    dc.SetFont(GetFont().Scaled(static_cast<float>(scale)));
    lines = wrapText(dc, text_, size.x);
  }
  const int height = dc.GetCharHeight();
  int y = wrap_ && !middle_ ? 0 : std::max(0, (size.y - height * static_cast<int>(lines.size())) / 2);
  const int margin = framed_ ? FromDIP(6) : 0;
  for (const auto& line : lines) {
    const int width = dc.GetTextExtent(line).x;
    dc.DrawText(line, align_ == Align::Left ? margin : align_ == Align::Right ? size.x - width - margin : (size.x - width) / 2, y);
    y += height;
  }
}

void Emblem::draw(wxDC& dc, wxGraphicsContext&) {
  const auto size = GetClientSize();
  if (!image_.IsOk() || size.x <= 0 || size.y <= 0) return;
  if (size_ != size) {
    const double screen = GetContentScaleFactor();
    const double scale = std::min(size.x * screen / image_.GetWidth(), size.y * screen / image_.GetHeight());
    bitmap_ = wxBitmap(image_.Scale(std::max(1, static_cast<int>(image_.GetWidth() * scale)), std::max(1, static_cast<int>(image_.GetHeight() * scale)), wxIMAGE_QUALITY_HIGH),
                       wxBITMAP_SCREEN_DEPTH, screen);
    size_ = size;
  }
  const auto shown = bitmap_.GetLogicalSize();
  dc.DrawBitmap(bitmap_, static_cast<int>((size.x - shown.x) / 2), static_cast<int>((size.y - shown.y) / 2), true);
}

// --- Button ---

Button::Button(wxWindow* parent, const std::string& label, Icon icon, std::function<void()> action, Look look)
    : Control(parent, true), label_(w(label)), icon_(icon), action_(std::move(action)), look_(look) {
  SetFont(font(this, look == Look::Menu ? 1.2 : look == Look::Small ? 0.95 : 1.0, true));
  SetCursor(wxCURSOR_HAND);
  SetLabel(label_);
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent&) { down_ = true; SetFocus(); Refresh(); });
  Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent&) { down_ = true; Refresh(); });
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& e) {
    const bool inside = down_ && GetClientRect().Contains(e.GetPosition());
    down_ = false;
    Refresh();
    if (inside) run();
  });
  Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
    if (e.GetKeyCode() == WXK_RETURN || e.GetKeyCode() == WXK_SPACE || e.GetKeyCode() == WXK_NUMPAD_ENTER) run();
    else e.Skip();
  });
}

// The action may destroy this button, so it runs after the event.
void Button::run() {
  if (!IsEnabled() || !action_) return;
  wxTheApp->CallAfter([self = wxWeakRef<Button>(this)] {
    // An action may open a dialog, during which a second click could arrive. Only one
    // action runs in each window.
    static std::set<wxWindow*> busy;
    if (!self || !self->IsEnabled()) return;
    auto* window = wxGetTopLevelParent(self);
    if (!busy.insert(window).second) return;
    struct Release {
      wxWindow* window;
      ~Release() { busy.erase(window); }
    } const release{window};
    const auto action = self->action_;
    action();
  });
}

void Button::setLabel(const std::string& label) {
  if (label_ == w(label)) return;
  label_ = w(label);
  SetLabel(label_);
  InvalidateBestSize();
  Refresh();
}

int Button::iconSize() const { return FromDIP(isLarge(icon_) ? 32 : look_ == Look::Menu ? 22 : 18); }

wxSize Button::DoGetBestClientSize() const {
  if (look_ == Look::Round) return FromDIP(wxSize(46, 46));
  wxClientDC dc(const_cast<Button*>(this));
  dc.SetFont(GetFont());
  const auto text = dc.GetMultiLineTextExtent(label_);
  if (look_ == Look::Tall) return {std::max(text.x, iconSize()) + FromDIP(20), text.y + iconSize() + FromDIP(14)};
  const int icon = icon_ == Icon::None ? 0 : iconSize() + FromDIP(8);
  return {text.x + icon + FromDIP(look_ == Look::Small ? 18 : 24), std::max(std::max(text.y, icon == 0 ? 0 : iconSize()) + FromDIP(8), FromDIP(look_ == Look::Menu ? 40 : 36))};
}

void Button::draw(wxDC& dc, wxGraphicsContext& gc) {
  const auto size = GetClientSize();
  const bool active = IsEnabled();
  const bool main = look_ == Look::Main && active;
  const wxColour ink = !active ? colour::quiet : main ? *wxWHITE : ink_;
  const double radius = look_ == Look::Round ? size.y / 2.0 - 1 : FromDIP(4);
  gc.SetPen(gc.CreatePen(wxGraphicsPenInfo(HasFocus() ? main ? colour::navy : colour::accent : colour::line, HasFocus() ? FromDIP(2) : 1)));
  if (main) gc.SetBrush(hover_ ? colour::accent.ChangeLightness(down_ ? 85 : 115) : colour::accent);
  else if (look_ == Look::Menu) gc.SetBrush(active && (hover_ || HasFocus()) ? *wxWHITE : wxColour(238, 236, 230));
  else gc.SetBrush(on_ ? colour::accentLight : active && hover_ ? (down_ ? colour::accentLight : wxColour(255, 253, 244)) : colour::button);
  // Menus lie on a picture, which would not show through round corners.
  if (look_ == Look::Menu) gc.DrawRectangle(0, 0, size.x - 1, size.y - 1);
  else gc.DrawRoundedRectangle(1, 1, size.x - 3, size.y - 3, radius);

  const auto text = dc.GetMultiLineTextExtent(label_);
  if (look_ == Look::Tall) {
    const int side = iconSize(), top = (size.y - side - text.y - FromDIP(2)) / 2;
    drawIcon(gc, this, icon_, {(size.x - side) / 2.0, static_cast<double>(top), static_cast<double>(side), static_cast<double>(side)}, ink, active);
    gc.Flush();
    dc.SetTextForeground(ink);
    dc.DrawLabel(label_, wxRect(0, top + side + FromDIP(2), size.x, text.y), wxALIGN_CENTRE);
    return;
  }
  const int icon = icon_ == Icon::None ? 0 : iconSize();
  const int gap = icon != 0 && !label_.empty() ? FromDIP(7) : 0;
  int x = look_ == Look::Menu ? FromDIP(10) : (size.x - text.x - icon - gap) / 2;
  if (icon != 0) drawIcon(gc, this, icon_, {static_cast<double>(x), (size.y - icon) / 2.0, static_cast<double>(icon), static_cast<double>(icon)}, ink, active);
  gc.Flush();
  dc.SetTextForeground(ink);
  dc.DrawLabel(label_, wxRect(x + icon + gap, (size.y - text.y) / 2, text.x + 1, text.y), wxALIGN_CENTRE_VERTICAL);
}

// --- Toggle ---

Toggle::Toggle(wxWindow* parent, const std::string& label, bool on, bool radio, std::function<void()> changed)
    : Control(parent, true), label_(w(label)), on_(on), radio_(radio), changed_(std::move(changed)) {
  SetLabel(label_);
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent&) { SetFocus(); flip(); });
  Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
    const int key = e.GetKeyCode();
    if (key == WXK_SPACE || key == WXK_RETURN) flip();
    else if (radio_ && (key == WXK_UP || key == WXK_LEFT)) step(-1);
    else if (radio_ && (key == WXK_DOWN || key == WXK_RIGHT)) step(1);
    else e.Skip();
  });
}

void Toggle::step(int by) {
  std::vector<Toggle*> group;
  for (auto* window : GetParent()->GetChildren())
    if (auto* toggle = dynamic_cast<Toggle*>(window); toggle != nullptr && toggle->radio_) group.push_back(toggle);
  const auto at = std::find(group.begin(), group.end(), this) - group.begin() + by;
  if (at < 0 || at >= static_cast<std::ptrdiff_t>(group.size())) return;
  auto* next = group[static_cast<std::size_t>(at)];
  next->flip();
  next->SetFocus();
}

void Toggle::flip() {
  if (radio_ && on_) return;
  on_ = !on_;
  Refresh();
  if (changed_) changed_();
}

wxSize Toggle::DoGetBestClientSize() const {
  wxClientDC dc(const_cast<Toggle*>(this));
  dc.SetFont(GetFont());
  const auto text = dc.GetMultiLineTextExtent(label_);
  return {text.x + FromDIP(30), std::max(text.y + FromDIP(4), FromDIP(28))};
}

void Toggle::draw(wxDC& dc, wxGraphicsContext& gc) {
  const double side = FromDIP(18), y = (GetClientSize().y - side) / 2;
  gc.SetPen(gc.CreatePen(wxGraphicsPenInfo(HasFocus() || hover_ ? colour::accent : colour::quiet, HasFocus() ? FromDIP(2) : 1)));
  gc.SetBrush(on_ ? colour::accent : colour::field);
  if (radio_) {
    gc.SetBrush(colour::field);
    gc.DrawEllipse(1, y, side, side);
    if (on_) {
      gc.SetPen(*wxTRANSPARENT_PEN);
      gc.SetBrush(colour::accent);
      gc.DrawEllipse(1 + side / 4, y + side / 4, side / 2, side / 2);
    }
  } else {
    gc.DrawRoundedRectangle(1, y, side, side, FromDIP(2));
    if (on_) {
      gc.SetPen(gc.CreatePen(wxGraphicsPenInfo(*wxWHITE, FromDIP(2))));
      auto path = gc.CreatePath();
      path.MoveToPoint(1 + side * 0.22, y + side * 0.52);
      path.AddLineToPoint(1 + side * 0.43, y + side * 0.74);
      path.AddLineToPoint(1 + side * 0.8, y + side * 0.28);
      gc.StrokePath(path);
    }
  }
  gc.Flush();
  dc.DrawLabel(label_, wxRect(FromDIP(26), 0, GetClientSize().x, GetClientSize().y), wxALIGN_CENTRE_VERTICAL);
}

// --- Slider ---

static constexpr int kSliderMargin = 13;  // room for half of the handle

Slider::Slider(wxWindow* parent, int low, int high, int value, std::function<void()> changed, int step)
    : Control(parent, true), low_(low), high_(high), value_(value), step_(step), changed_(std::move(changed)) {
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) { SetFocus(); CaptureMouse(); follow(e.GetX()); });
  Bind(wxEVT_MOTION, [this](wxMouseEvent& e) { if (HasCapture()) follow(e.GetX()); });
  Bind(wxEVT_LEFT_UP, [this](wxMouseEvent&) { if (HasCapture()) ReleaseMouse(); });
  Bind(wxEVT_MOUSE_CAPTURE_LOST, [](wxMouseCaptureLostEvent&) {});
  Bind(wxEVT_MOUSEWHEEL, [this](wxMouseEvent& e) { choose(value_ + (e.GetWheelRotation() > 0 ? step_ : -step_)); });
  Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
    const int page = std::max(step_, (high_ - low_) / 10);
    switch (e.GetKeyCode()) {
      case WXK_LEFT: case WXK_DOWN: choose(value_ - step_); break;
      case WXK_RIGHT: case WXK_UP: choose(value_ + step_); break;
      case WXK_PAGEDOWN: choose(value_ - page); break;
      case WXK_PAGEUP: choose(value_ + page); break;
      case WXK_HOME: choose(low_); break;
      case WXK_END: choose(high_); break;
      default: e.Skip();
    }
  });
}

void Slider::set(int value) {
  value_ = std::clamp(value, low_, std::max(low_, high_));
  Refresh();
}

void Slider::setRange(int low, int high) {
  low_ = low;
  high_ = std::max(low, high);
  set(value_);
}

void Slider::choose(int value) {
  const int old = value_;
  set(value);
  if (value_ != old && changed_) changed_();
}

void Slider::follow(int x) {
  const double margin = FromDIP(kSliderMargin), track = std::max(1.0, GetClientSize().x - 2 * margin);
  const double t = std::clamp((x - margin) / track, 0.0, 1.0);
  const int steps = static_cast<int>(std::lround(t * (high_ - low_) / step_));
  choose(t >= 1 ? high_ : low_ + steps * step_);
}

void Slider::draw(wxDC&, wxGraphicsContext& gc) {
  const auto size = GetClientSize();
  const double margin = FromDIP(kSliderMargin), track = size.x - 2 * margin, y = size.y / 2.0, thick = FromDIP(6);
  const double at = margin + (high_ > low_ ? track * (value_ - low_) / (high_ - low_) : 0);
  const bool active = IsEnabled() && high_ > low_;
  gc.SetPen(colour::line);
  gc.SetBrush(colour::field);
  gc.DrawRoundedRectangle(margin, y - thick / 2, track, thick, thick / 2);
  if (active) {
    gc.SetPen(*wxTRANSPARENT_PEN);
    gc.SetBrush(wxColour(120, 158, 208));
    if (at > margin) gc.DrawRoundedRectangle(margin, y - thick / 2, at - margin, thick, thick / 2);
  }
  gc.SetPen(gc.CreatePen(wxGraphicsPenInfo(active ? colour::accent : colour::line, HasFocus() ? FromDIP(3) : FromDIP(1.5))));
  gc.SetBrush(active ? (hover_ ? colour::accentLight : *wxWHITE) : colour::button);
  const double r = FromDIP(11);
  gc.DrawEllipse(at - r, y - r, 2 * r, 2 * r);
}

// --- Tabs ---

Tabs::Tabs(wxWindow* parent, const std::vector<std::string>& names, std::function<void(int)> chosen) : Control(parent, true), chosen_(std::move(chosen)) {
  SetFont(font(this, 1.05, true));
  for (const auto& name : names) names_.push_back(w(name));
  wxClientDC dc(this);
  dc.SetFont(GetFont());
  int x = 0;
  for (const auto& name : names_) ends_.push_back(x += dc.GetTextExtent(name).x + FromDIP(24));
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
    SetFocus();
    if (const int i = tabAt(e.GetX()); i >= 0) select(i);
  });
  Bind(wxEVT_MOTION, [this](wxMouseEvent& e) {
    if (const int i = tabAt(e.GetX()); i != under_) under_ = i, Refresh();
  });
  Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
    const int n = static_cast<int>(names_.size());
    if (e.GetKeyCode() == WXK_LEFT) select((selected_ + n - 1) % n);
    else if (e.GetKeyCode() == WXK_RIGHT) select((selected_ + 1) % n);
    else e.Skip();
  });
}

int Tabs::tabAt(int x) const {
  for (std::size_t i = 0; i < ends_.size(); ++i)
    if (x < ends_[i]) return static_cast<int>(i);
  return -1;
}

void Tabs::select(int index) {
  if (index < 0 || index >= static_cast<int>(names_.size())) return;
  selected_ = index;
  if (marked_ == index) marked_ = -1;
  Refresh();
  if (chosen_) chosen_(index);
}

wxSize Tabs::DoGetBestClientSize() const { return {ends_.empty() ? 0 : ends_.back() + 1, FromDIP(42)}; }

void Tabs::draw(wxDC& dc, wxGraphicsContext& gc) {
  const int height = GetClientSize().y;
  int x = 0;
  for (std::size_t i = 0; i < names_.size(); ++i) {
    const bool on = static_cast<int>(i) == selected_;
    gc.SetPen(on && HasFocus() ? colour::accent : colour::line);
    gc.SetBrush(on ? colour::paper : hover_ && static_cast<int>(i) == under_ ? wxColour(236, 232, 220) : wxColour(214, 212, 204));
    gc.DrawRoundedRectangle(x + 1, on ? 1 : FromDIP(4), ends_[i] - x - FromDIP(3), height + FromDIP(8), FromDIP(5));
    if (static_cast<int>(i) == marked_ && !on) {
      gc.SetPen(*wxTRANSPARENT_PEN);
      gc.SetBrush(colour::bad);
      gc.DrawEllipse(ends_[i] - FromDIP(13), FromDIP(8), FromDIP(7), FromDIP(7));
    }
    x = ends_[i];
  }
  gc.Flush();
  x = 0;
  for (std::size_t i = 0; i < names_.size(); ++i) {
    dc.SetTextForeground(static_cast<int>(i) == selected_ ? colour::accent : colour::ink);
    dc.DrawLabel(names_[i], wxRect(x, FromDIP(3), ends_[i] - x, height - FromDIP(3)), wxALIGN_CENTRE);
    x = ends_[i];
  }
}

// --- Meter ---

void Meter::draw(wxDC& dc, wxGraphicsContext& gc) {
  const auto size = GetClientSize();
  gc.SetPen(colour::quiet);
  gc.SetBrush(colour::field);
  gc.DrawRectangle(0, 0, size.x - 1, size.y - 1);
  const auto height = [&](int percent) { return (size.y - 2) * std::clamp(percent, 0, 100) / 100.0; };
  const double now = height(now_), later = std::max(now, height(later_));
  gc.SetPen(*wxTRANSPARENT_PEN);
  gc.SetBrush(wxColour(ink_.Red(), ink_.Green(), ink_.Blue(), 70));
  gc.DrawRectangle(1, size.y - 1 - later, size.x - 2, later - now);
  gc.SetBrush(wxColour(ink_.Red(), ink_.Green(), ink_.Blue(), 145));
  gc.DrawRectangle(1, size.y - 1 - now, size.x - 2, now);
  gc.Flush();
  dc.SetFont(font(this, 0.95, true));
  dc.SetTextForeground(colour::ink);
  dc.DrawLabel(wxString::Format("%d%%", later_), wxRect(size), wxALIGN_CENTRE);
}

// --- Table ---

Table::Table(wxWindow* parent, std::vector<TableColumn> columns, bool header) : columns_(std::move(columns)), header_(header) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxNO_BORDER | wxWANTS_CHARS | wxFULL_REPAINT_ON_RESIZE);
  SetFont(font(this));
  SetMinSize(FromDIP(wxSize(100, 60)));
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) { paint(); });
  Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { scrollTo(top_); e.Skip(); });
  const auto scroll = [this](wxScrollWinEvent& e) {
    const auto type = e.GetEventType();
    int top = top_;
    if (type == wxEVT_SCROLLWIN_LINEUP) --top;
    else if (type == wxEVT_SCROLLWIN_LINEDOWN) ++top;
    else if (type == wxEVT_SCROLLWIN_PAGEUP) top -= visibleRows();
    else if (type == wxEVT_SCROLLWIN_PAGEDOWN) top += visibleRows();
    else if (type == wxEVT_SCROLLWIN_TOP) top = 0;
    else if (type == wxEVT_SCROLLWIN_BOTTOM) top = static_cast<int>(rows_.size());
    else top = e.GetPosition();
    scrollTo(top);
  };
  for (const auto& type : {wxEVT_SCROLLWIN_LINEUP, wxEVT_SCROLLWIN_LINEDOWN, wxEVT_SCROLLWIN_PAGEUP, wxEVT_SCROLLWIN_PAGEDOWN,
                           wxEVT_SCROLLWIN_TOP, wxEVT_SCROLLWIN_BOTTOM, wxEVT_SCROLLWIN_THUMBTRACK, wxEVT_SCROLLWIN_THUMBRELEASE})
    Bind(type, scroll);
  Bind(wxEVT_MOUSEWHEEL, [this](wxMouseEvent& e) { scrollTo(top_ + (e.GetWheelRotation() > 0 ? -2 : 2)); });
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
    SetFocus();
    if (const auto [row, column] = cellAt(e.GetPosition()); row >= 0) select(row);
  });
  Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent& e) {
    const auto [row, column] = cellAt(e.GetPosition());
    if (row < 0) return;
    select(row);
    if (onDouble) onDouble(row, column);
  });
  Bind(wxEVT_RIGHT_DOWN, [this](wxMouseEvent& e) {
    const auto [row, column] = cellAt(e.GetPosition());
    if (row < 0) return;
    select(row);
    if (onMenu) onMenu(row);
  });
  Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent& e) {
    const int last = static_cast<int>(rows_.size()) - 1;
    if (e.GetKeyCode() == WXK_UP) select(std::max(0, selected_ - 1));
    else if (e.GetKeyCode() == WXK_DOWN) select(std::min(last, selected_ + 1));
    else if (e.GetKeyCode() == WXK_TAB) Navigate(e.ShiftDown() ? 0 : wxNavigationKeyEvent::IsForward);
    else if (e.GetKeyCode() == WXK_RETURN && selected_ >= 0 && onMenu) onMenu(selected_);
    else e.Skip();
  });
  Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent& e) { Refresh(); e.Skip(); });
  Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) { Refresh(); e.Skip(); });
}

int Table::rowHeight() const { return GetCharHeight() + FromDIP(5); }
int Table::visibleRows() const { return std::max(1, (GetClientSize().y - headerHeight()) / rowHeight()); }

void Table::scrollTo(int top) {
  const int count = static_cast<int>(rows_.size()), visible = visibleRows();
  top_ = std::clamp(top, 0, std::max(0, count - visible));
  SetScrollbar(wxVERTICAL, top_, visible, count);
  Refresh();
}

void Table::setRows(std::vector<std::vector<TableCell>> rows) {
  rows_ = std::move(rows);
  selected_ = std::min(selected_, static_cast<int>(rows_.size()) - 1);
  scrollTo(top_);
}

void Table::select(int row) {
  if (row == -1 && selected_ != -1) {  // nothing
    selected_ = -1;
    return Refresh();
  }
  if (!selectable_ || row < 0 || row >= static_cast<int>(rows_.size())) return;
  const bool changed = row != selected_;
  selected_ = row;
  if (row < top_) scrollTo(row);
  else if (row >= top_ + visibleRows()) scrollTo(row - visibleRows() + 1);
  Refresh();
  if (changed && onSelect) onSelect(row);
}

std::pair<int, int> Table::cellAt(const wxPoint& p) const {
  if (p.y < headerHeight()) return {-1, -1};
  const int row = top_ + (p.y - headerHeight()) / rowHeight();
  if (row >= static_cast<int>(rows_.size())) return {-1, -1};
  int weights = 0, x = 0;
  for (const auto& c : columns_) weights += c.weight;
  for (std::size_t i = 0; i < columns_.size(); ++i) {
    x += columns_[i].weight;
    if (p.x < GetClientSize().x * x / weights) return {row, static_cast<int>(i)};
  }
  return {row, static_cast<int>(columns_.size()) - 1};
}

namespace {

}  // namespace

void Table::paint() {
  wxAutoBufferedPaintDC dc(this);
  dc.SetBackground(colour::paper);
  dc.Clear();
  const auto size = GetClientSize();
  const int height = rowHeight(), pad = FromDIP(5);
  int weights = 0;
  for (const auto& c : columns_) weights += c.weight;
  const auto edge = [&](std::size_t column) {
    int sum = 0;
    for (std::size_t i = 0; i < column; ++i) sum += columns_[i].weight;
    return size.x * sum / weights;
  };
  if (header_) {
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(colour::button);
    dc.DrawRectangle(0, 0, size.x, height);
    dc.SetFont(font(this, 0.95, true));
    dc.SetTextForeground(colour::navy);
    for (std::size_t i = 0; i < columns_.size(); ++i) {
      const wxRect r(edge(i) + pad, 0, edge(i + 1) - edge(i) - 2 * pad, height);
      dc.DrawLabel(wxControl::Ellipsize(w(columns_[i].title), dc, wxELLIPSIZE_END, r.width), r, wxALIGN_CENTRE_VERTICAL | (columns_[i].right ? wxALIGN_RIGHT : wxALIGN_LEFT));
    }
  }
  for (int row = top_; row < static_cast<int>(rows_.size()); ++row) {
    const int y = headerHeight() + (row - top_) * height;
    if (y >= size.y) break;
    const bool chosen = selectable_ && row == selected_;
    if (chosen) {
      dc.SetPen(HasFocus() ? wxPen(colour::accent) : *wxTRANSPARENT_PEN);
      dc.SetBrush(wxColour(200, 218, 242));
      dc.DrawRectangle(0, y, size.x, height);
    }
    const auto& cells = rows_[static_cast<std::size_t>(row)];
    for (std::size_t i = 0; i < cells.size() && i < columns_.size(); ++i) {
      const auto& cell = cells[i];
      const wxRect r(edge(i) + pad, y, edge(i + 1) - edge(i) - 2 * pad, height);
      if (cell.swatch.IsOk()) {
        dc.SetPen(colour::quiet);
        dc.SetBrush(cell.swatch);
        dc.DrawRectangle(r.x - pad + 1, y + 1, r.width + 2 * pad - 2, height - 2);
      }
      if (cell.face != Icon::None) {
        const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        const int side = std::min(height - FromDIP(2), FromDIP(20));
        drawIcon(*gc, this, cell.face, {r.x + (r.width - side) / 2.0, y + (height - side) / 2.0, static_cast<double>(side), static_cast<double>(side)}, cell.ink, true);
      }
      dc.SetFont(font(this, 1.0, cell.bold));
      dc.SetTextForeground(cell.ink);
      dc.DrawLabel(wxControl::Ellipsize(w(cell.text), dc, wxELLIPSIZE_END, r.width), r, wxALIGN_CENTRE_VERTICAL | (columns_[i].right ? wxALIGN_RIGHT : wxALIGN_LEFT));
    }
    dc.SetPen(wxColour(228, 226, 218));
    dc.DrawLine(0, y + height - 1, size.x, y + height - 1);
  }
}

// --- TextView ---

TextView::TextView(wxWindow* parent)
    : wxTextCtrl(parent, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY | wxTE_RICH2 | wxNO_BORDER) {
  SetBackgroundColour(colour::paper);
  SetForegroundColour(colour::ink);
  SetFont(font(this));
  SetMinSize(FromDIP(wxSize(100, 50)));
}

void TextView::setLines(const std::vector<Line>& lines) {
  static const std::map<Tone, wxColour> inks{{Tone::Plain, colour::ink},     {Tone::Good, colour::good}, {Tone::Info, colour::info},
                                             {Tone::Science, colour::science}, {Tone::Money, colour::money}, {Tone::Bad, colour::bad},
                                             {Tone::Quiet, colour::quiet},   {Tone::Title, colour::navy}};
  Freeze();
  Clear();
  bool first = true;
  for (const auto& line : lines) {
    if (!first) AppendText("\n");
    first = false;
    wxTextAttr style(inks.at(line.tone), colour::paper, font(this, 1.0, line.bold), line.centred ? wxTEXT_ALIGNMENT_CENTRE : wxTEXT_ALIGNMENT_LEFT);
    SetDefaultStyle(style);
    AppendText(w(line.text));
  }
  SetInsertionPoint(0);
  ShowPosition(0);
  Thaw();
}

// --- Chart ---

void Chart::draw(wxDC& dc, wxGraphicsContext& gc) { drawInto(dc, gc, GetClientSize()); }

wxImage Chart::picture(const wxSize& size) {
  wxBitmap bitmap(size.x, size.y, 24);
  wxMemoryDC dc(bitmap);
  dc.SetBackground(*wxWHITE_BRUSH);
  dc.Clear();
  dc.SetFont(GetFont());
  {
    const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    drawInto(dc, *gc, size);
  }
  dc.SelectObject(wxNullBitmap);
  return bitmap.ConvertToImage();
}

void Chart::drawInto(wxDC& dc, wxGraphicsContext& gc, const wxSize& size) {
  std::size_t points = 2;
  double top = 1;
  for (const auto& c : curves_) {
    points = std::max(points, c.values.size());
    for (double v : c.values) top = std::max(top, v);
  }
  dc.SetFont(font(this, 0.85));
  const int text = dc.GetCharHeight(), titleHeight = title_.empty() ? text / 2 : text * 3 / 2;
  // Steps of 1, 2 or 5 times a power of ten.
  double step = std::pow(10, std::floor(std::log10(top)));
  if (top / step < 2) step /= 5;
  else if (top / step < 5) step /= 2;
  step = std::max(1.0, step);
  const int marks = static_cast<int>(std::ceil(top / step));
  top = marks * step;
  const int left = dc.GetTextExtent(wxString::Format("%.0f", top)).x + FromDIP(8);
  const wxRect2DDouble area(left, titleHeight, size.x - left - FromDIP(10), size.y - titleHeight - text - FromDIP(6));
  if (area.m_width < 10 || area.m_height < 10) return;
  gc.SetPen(colour::line);
  gc.SetBrush(*wxWHITE_BRUSH);
  gc.DrawRectangle(area.m_x, area.m_y, area.m_width, area.m_height);
  const auto X = [&](std::size_t i) { return area.m_x + area.m_width * static_cast<double>(i) / static_cast<double>(points - 1); };
  const auto Y = [&](double v) { return area.m_y + area.m_height * (1 - v / top); };
  gc.SetPen(wxColour(226, 226, 226));
  for (int i = 1; i < marks; ++i) gc.StrokeLine(area.m_x, Y(i * step), area.m_x + area.m_width, Y(i * step));
  for (bool strong : {false, true})
    for (const auto& c : curves_) {
      if (c.strong != strong || c.values.empty()) continue;
      gc.SetPen(gc.CreatePen(wxGraphicsPenInfo(c.ink, FromDIP(strong ? 3 : 2)).Join(wxJOIN_ROUND)));
      auto path = gc.CreatePath();
      path.MoveToPoint(X(0), Y(c.values[0]));
      for (std::size_t i = 1; i < c.values.size(); ++i) path.AddLineToPoint(X(i), Y(c.values[i]));
      if (c.values.size() == 1) path.AddLineToPoint(X(0) + 2, Y(c.values[0]));
      gc.StrokePath(path);
    }
  gc.Flush();
  dc.SetTextForeground(colour::quiet);
  for (int i = 0; i <= marks; ++i) {
    if (marks > 1 && area.m_height / marks < text && i % 2 != 0) continue;
    const auto label = wxString::Format("%.0f", i * step);
    dc.DrawText(label, left - FromDIP(4) - dc.GetTextExtent(label).x, static_cast<int>(Y(i * step)) - text / 2);
  }
  const auto every = std::max<std::size_t>(1, (points * static_cast<std::size_t>(FromDIP(34))) / static_cast<std::size_t>(area.m_width) + 1);
  for (std::size_t i = 0; i < points; i += every) {
    const auto label = wxString::Format("%d", static_cast<int>(i) + firstX_);
    dc.DrawText(label, static_cast<int>(X(i)) - dc.GetTextExtent(label).x / 2, static_cast<int>(area.m_y + area.m_height) + FromDIP(3));
  }
  dc.SetTextForeground(colour::navy);
  dc.SetFont(font(this, 0.95, true));
  dc.DrawText(title_, static_cast<int>(area.m_x + area.m_width / 2) - dc.GetTextExtent(title_).x / 2, 0);
}

// --- MapView ---

MapView::MapView(wxWindow* parent) : Control(parent) {
  SetMinSize(FromDIP(wxSize(260, 260)));
  Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& e) {
    if (map_.width == 0 || side_ == 0 || !onClick) return;
    const auto size = GetClientSize();
    const int x = e.GetX() - (size.x - side_) / 2, y = e.GetY() - (size.y - side_) / 2;
    if (x < 0 || y < 0 || x >= side_ || y >= side_) return;
    const int c = map_.at(x * map_.width / side_, y * map_.width / side_);
    if (visible_[static_cast<std::size_t>(c)]) onClick(c);
  });
  Bind(wxEVT_RIGHT_DOWN, [this](wxMouseEvent&) { if (onMenu) onMenu(); });
}

void MapView::clear() {
  map_ = {};
  Refresh();
}

void MapView::highlight(int country) {
  if (highlight_ == country) return;
  highlight_ = country;
  side_ = 0;
  Refresh();
}

void MapView::showNames(bool on) {
  names_ = on;
  Refresh();
}

void MapView::show(const GameState& state, std::vector<bool> visible, const std::vector<std::uint8_t>& oldOwners) {
  map_ = state.map;
  visible_ = std::move(visible);
  old_ = oldOwners;
  side_ = 0;
  labels_.clear();
  for (int c = 1; c <= state.countryCount; ++c) {
    const auto& cells = map_.cells[static_cast<std::size_t>(c)];
    if (cells.empty() || !visible_[static_cast<std::size_t>(c)]) continue;
    double x = 0, y = 0;
    for (int cell : cells) x += cell % map_.width, y += cell / map_.width;
    x /= static_cast<double>(cells.size());
    y /= static_cast<double>(cells.size());
    // The centre may lie in another country or at a border, so take a cell well inside, but
    // not far from it.
    double best = -1e9, bx = x, by = y;
    for (int cell : cells) {
      const int cx = cell % map_.width, cy = cell / map_.width;
      int depth = 0;
      for (bool inside = true; inside && depth < 8;) {
        ++depth;
        for (const auto& [dx, dy] : {std::pair{depth, 0}, {-depth, 0}, {0, depth / 2}, {0, -(depth / 2)}}) {
          const int nx = cx + dx, ny = cy + dy;
          inside = inside && nx >= 0 && ny >= 0 && nx < map_.width && ny < map_.width && map_.at(nx, ny) == c;
        }
      }
      const double value = 3 * depth - std::hypot(cx - x, cy - y);
      if (value > best) best = value, bx = cx, by = cy;
    }
    labels_.push_back({w(countryName(state, c)), (bx + 0.5) / map_.width, (by + 0.5) / map_.width});
  }
  Refresh();
}

void MapView::render(int side) {
  side_ = side;
  wxImage image(side, side, false);
  auto* data = image.GetData();
  const int n = map_.width;
  const auto owner = [&](int x, int y) { return static_cast<int>(map_.owner[static_cast<std::size_t>((y * n / side) * n + x * n / side)]); };
  const int stripe = FromDIP(8), edge = std::max(1, FromDIP(1));
  for (int y = 0; y < side; ++y)
    for (int x = 0; x < side; ++x) {
      const int c = owner(x, y);
      const bool seen = visible_[static_cast<std::size_t>(c)];
      wxColour ink = seen ? countryColour(c) : (x + y) % stripe < stripe / 4 ? wxColour(170, 170, 166) : wxColour(208, 207, 202);
      if (seen && !old_.empty()) {
        // Land that changed hands last year shows stripes of the former owner.
        const int before = old_[static_cast<std::size_t>((y * n / side) * n + x * n / side)];
        if (before != 0 && before != c && (x + y) % stripe < stripe / 3) ink = countryColour(before);
      }
      bool border = false, strong = false;
      const int reach = seen && c == highlight_ ? 2 * edge : edge;
      for (int d = 1; d <= reach && !border; ++d)
        for (const auto& [dx, dy] : {std::pair{d, 0}, {-d, 0}, {0, d}, {0, -d}}) {
          const int nx = x + dx, ny = y + dy;
          if (nx < 0 || ny < 0 || nx >= side || ny >= side) continue;
          const int other = owner(nx, ny);
          if (other == c) continue;
          if (!seen && !visible_[static_cast<std::size_t>(other)]) continue;
          border = true;
          strong = c == highlight_;
        }
      if (border) ink = strong ? *wxWHITE : wxColour(120, 60, 20);
      const auto at = static_cast<std::size_t>(3 * (y * side + x));
      data[at] = ink.Red();
      data[at + 1] = ink.Green();
      data[at + 2] = ink.Blue();
    }
  bitmap_ = wxBitmap(image);
}

void MapView::draw(wxDC& dc, wxGraphicsContext& gc) {
  const auto size = GetClientSize();
  const int side = std::min(size.x, size.y);
  const wxPoint at((size.x - side) / 2, (size.y - side) / 2);
  if (map_.width == 0) {
    gc.SetPen(gc.CreatePen(wxGraphicsPenInfo(colour::ink, FromDIP(2))));
    gc.SetBrush(wxColour(255, 255, 255, 60));
    gc.DrawRectangle(at.x + 1, at.y + 1, side - 3, side - 3);
    return;
  }
  if (side != side_) render(side);
  dc.DrawBitmap(bitmap_, at);
  dc.SetPen(colour::ink);
  dc.SetBrush(*wxTRANSPARENT_BRUSH);
  dc.DrawRectangle(at, wxSize(side, side));
  if (!names_) return;
  dc.SetFont(font(this, 0.95, true));
  for (const auto& name : labels_) {
    const auto extent = dc.GetTextExtent(name.text);
    const int x = std::clamp(static_cast<int>(name.x * side) - extent.x / 2, 2, std::max(2, side - extent.x - 2)) + at.x;
    const int y = std::clamp(static_cast<int>(name.y * side) - extent.y / 2, 1, side - extent.y - 1) + at.y;
    dc.SetTextForeground(*wxBLACK);
    for (int dx = -1; dx <= 1; ++dx)
      for (int dy = -1; dy <= 1; ++dy) dc.DrawText(name.text, x + dx, y + dy);
    dc.SetTextForeground(*wxWHITE);
    dc.DrawText(name.text, x, y);
  }
}

}  // namespace general::ui

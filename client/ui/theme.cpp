#include "client/ui/theme.h"

#include <wx/modalhook.h>
#include <wx/dcbuffer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>

#include "client/core/texts.h"

namespace general::ui {
namespace {

void paintSky(wxDC& dc, const wxWindow* page, const wxPoint& offset, const wxSize& size) {
  const int height = std::max(1, page->GetClientSize().y);
  for (int y = 0; y < size.y; ++y) {
    const double t = std::clamp(static_cast<double>(y + offset.y) / height, 0.0, 1.0);
    const auto mix = [&](unsigned char a, unsigned char b) { return static_cast<unsigned char>(a + (b - a) * t); };
    dc.SetPen(wxColour(mix(colour::skyTop.Red(), colour::skyBottom.Red()), mix(colour::skyTop.Green(), colour::skyBottom.Green()),
                       mix(colour::skyTop.Blue(), colour::skyBottom.Blue())));
    dc.DrawLine(0, y, size.x, y);
  }
}

}  // namespace

wxFont font(const wxWindow* window, double size, bool bold) {
  auto f = wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT);
  (void)window;
  f.SetFractionalPointSize(f.GetFractionalPointSize() * size);
  if (bold) f.SetWeight(wxFONTWEIGHT_BOLD);
  return f;
}

wxColour countryColour(int country) {
  static const std::array<wxColour, 20> list{
      wxColour(232, 32, 32),   wxColour(24, 32, 136),   wxColour(16, 128, 32),   wxColour(40, 40, 44),    wxColour(84, 24, 140),
      wxColour(40, 212, 224),  wxColour(140, 24, 132),  wxColour(248, 232, 48),  wxColour(136, 132, 24),  wxColour(128, 132, 136),
      wxColour(24, 128, 248),  wxColour(248, 128, 240), wxColour(128, 240, 128), wxColour(136, 132, 248), wxColour(248, 132, 64),
      wxColour(124, 124, 188), wxColour(224, 224, 224), wxColour(248, 132, 128), wxColour(252, 248, 196), wxColour(16, 128, 128)};
  return list[static_cast<std::size_t>(std::clamp(country, 1, 20) - 1)];
}

wxArrayString wrapText(wxDC& dc, const wxString& text, int width) {
  wxArrayString lines;
  for (const auto& paragraph : wxSplit(text, '\n', '\0')) {
    wxString line;
    for (const auto& word : wxSplit(paragraph, ' ', '\0')) {
      const wxString longer = line.empty() ? word : line + " " + word;
      if (!line.empty() && dc.GetTextExtent(longer).x > width) {
        lines.push_back(line);
        line = word;
      } else {
        line = longer;
      }
    }
    lines.push_back(line);
  }
  return lines;
}

namespace {
int modalDepth = 0;

class DialogCounter : public wxModalDialogHook {
protected:
  int Enter(wxDialog*) override {
    ++modalDepth;
    return wxID_NONE;
  }
  void Exit(wxDialog*) override { --modalDepth; }
};
}  // namespace

bool isModal() {
  static DialogCounter counter;
  static const bool registered = (counter.Register(), true);
  return registered && modalDepth > 0;
}
ModalScope::ModalScope() { ++modalDepth; }
ModalScope::~ModalScope() { --modalDepth; }

bool ask(wxWindow* parent, const std::string& text, bool noIsDefault) {
  wxMessageDialog dialog(parent, w(text), wxTheApp->GetAppDisplayName(), wxYES_NO | (noIsDefault ? wxNO_DEFAULT | wxICON_WARNING : wxICON_QUESTION));
  dialog.SetYesNoLabels(w(tr("yes")), w(tr("no")));
  return dialog.ShowModal() == wxID_YES;
}

void tell(wxWindow* parent, const std::string& text) { wxMessageBox(w(text), wxTheApp->GetAppDisplayName(), wxOK | wxICON_INFORMATION, parent); }

Page::Page(wxWindow* parent) : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL | wxNO_BORDER | wxFULL_REPAINT_ON_RESIZE) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  SetForegroundColour(colour::ink);
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    if (GetParent()->IsTopLevel()) background(dc, {}, GetClientSize());
    else paintBehind(dc, this);
    decorate(dc);
  });
}

void Page::background(wxDC& dc, const wxPoint& offset, const wxSize& size) { paintSky(dc, this, offset, size); }

Card::Card(wxWindow* parent, const std::string& title)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL | wxNO_BORDER | wxFULL_REPAINT_ON_RESIZE),
      title_(title),
      body_(new wxBoxSizer(wxVERTICAL)) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  SetForegroundColour(colour::ink);
  auto* outer = new wxBoxSizer(wxVERTICAL);
  outer->AddSpacer(titleHeight());
  auto* inner = new wxBoxSizer(wxVERTICAL);
  inner->Add(body_, 1, wxEXPAND | wxALL, FromDIP(6));
  outer->Add(inner, 1, wxEXPAND | wxRIGHT | wxBOTTOM, FromDIP(3));
  SetSizer(outer);
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    paintBehind(dc, this);
    const auto r = sheet();
    {
      const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
      gc->SetPen(*wxTRANSPARENT_PEN);
      gc->SetBrush(colour::shadow);
      gc->DrawRoundedRectangle(r.x + FromDIP(3), r.y + FromDIP(3), r.width - 1, r.height - 1, FromDIP(3));
      gc->SetPen(colour::line);
      gc->SetBrush(colour::paper);
      gc->DrawRoundedRectangle(r.x, r.y, r.width - 1, r.height - 1, FromDIP(3));
    }
    if (!title_.empty()) {
      dc.SetFont(font(this, 1.0, true));
      dc.SetTextForeground(titleInk_);
      dc.DrawText(wxControl::Ellipsize(w(title_), dc, wxELLIPSIZE_END, r.width), FromDIP(2), 0);
    }
  });
}

int Card::titleHeight() const { return title_.empty() ? 0 : GetTextExtent("Ag").y + FromDIP(5); }

wxRect Card::sheet() const {
  const auto size = GetClientSize();
  const int top = titleHeight();
  return {0, top, size.x - FromDIP(3), size.y - top - FromDIP(3)};
}

void Card::setTitle(const std::string& title, const wxColour& ink) {
  if (title_ == title && titleInk_ == ink) return;
  title_ = title;
  titleInk_ = ink;
  Refresh();
}

void paintBehind(wxDC& dc, wxWindow* window) {
  const auto size = window->GetClientSize();
  wxPoint offset;
  for (auto* at = window; at != nullptr && !at->IsTopLevel();) {
    auto* parent = at->GetParent();
    offset += at->GetPosition();
    if (dynamic_cast<Card*>(parent) != nullptr) {
      dc.SetBackground(colour::paper);
      dc.Clear();
      return;
    }
    if (dynamic_cast<Page*>(parent) != nullptr) {
      // Pages may contain pages; the outermost one has the background.
      auto* page = parent;
      while (!page->GetParent()->IsTopLevel()) {
        offset += page->GetPosition();
        page = page->GetParent();
      }
      if (auto* outermost = dynamic_cast<Page*>(page)) outermost->background(dc, offset, size);
      else paintSky(dc, page, offset, size);
      return;
    }
    at = parent;
  }
  dc.SetBackground(colour::paper);
  dc.Clear();
}

void drawIcon(wxGraphicsContext& gc, Icon icon, const wxRect2DDouble& a, const wxColour& ink) {
  const double s = a.m_width / 16;
  const auto X = [&](double v) { return a.m_x + v * s; };
  const auto Y = [&](double v) { return a.m_y + v * s; };
  gc.SetPen(gc.CreatePen(wxGraphicsPenInfo(ink, 1.6 * s).Cap(wxCAP_ROUND).Join(wxJOIN_ROUND)));
  gc.SetBrush(*wxTRANSPARENT_BRUSH);
  const auto lines = [&](std::initializer_list<std::array<double, 2>> points, bool close = false, bool fill = false) {
    auto path = gc.CreatePath();
    bool first = true;
    for (const auto& p : points) {
      if (first) path.MoveToPoint(X(p[0]), Y(p[1]));
      else path.AddLineToPoint(X(p[0]), Y(p[1]));
      first = false;
    }
    if (close) path.CloseSubpath();
    if (fill) {
      gc.SetBrush(ink);
      gc.FillPath(path);
      gc.SetBrush(*wxTRANSPARENT_BRUSH);
    }
    gc.StrokePath(path);
  };
  const auto circle = [&](double x, double y, double r) { gc.DrawEllipse(X(x - r), Y(y - r), 2 * r * s, 2 * r * s); };
  const auto box = [&](double x, double y, double width, double height) { gc.DrawRectangle(X(x), Y(y), width * s, height * s); };
  switch (icon) {
    case Icon::None: break;
    case Icon::Next: lines({{5, 3}, {12, 8}, {5, 13}}, true, true); break;
    case Icon::Back: lines({{8, 3}, {3, 8}, {8, 13}}); lines({{3, 8}, {13, 8}}); break;
    case Icon::Exit: lines({{4, 4}, {12, 12}}); lines({{12, 4}, {4, 12}}); break;
    case Icon::Help:
    case Icon::Info: {
      circle(8, 8, 6.5);
      const bool help = icon == Icon::Help;
      if (help) lines({{6, 6.2}, {7, 5}, {9, 5}, {10, 6.2}, {8, 8.2}, {8, 9.3}});
      else lines({{8, 7.5}, {8, 11.5}});
      lines({{8, help ? 11.5 : 4.8}, {8, help ? 11.6 : 4.9}});
      break;
    }
    case Icon::Computer: box(2, 3, 12, 8); lines({{5, 14}, {11, 14}}); lines({{8, 11}, {8, 14}}); break;
    case Icon::Save: box(2.5, 2.5, 11, 11); box(5, 8.5, 6, 5); box(5.5, 2.5, 5, 3); break;
    case Icon::Options:
      circle(8, 8, 2.4);
      for (int i = 0; i < 8; ++i) {
        const double t = i * std::numbers::pi / 4;
        lines({{8 + 4.2 * std::cos(t), 8 + 4.2 * std::sin(t)}, {8 + 6.2 * std::cos(t), 8 + 6.2 * std::sin(t)}});
      }
      circle(8, 8, 4.4);
      break;
    case Icon::Map: lines({{2, 4}, {6, 2.5}, {10, 4}, {14, 2.5}, {14, 12}, {10, 13.5}, {6, 12}, {2, 13.5}}, true); lines({{6, 2.5}, {6, 12}}); lines({{10, 4}, {10, 13.5}}); break;
    case Icon::Flag: lines({{4, 14}, {4, 2.5}, {12.5, 5.2}, {4, 8.5}}); break;
    case Icon::Graph: lines({{2.5, 2}, {2.5, 13.5}, {14, 13.5}}); lines({{4.5, 10.5}, {7.5, 6.5}, {10, 8.5}, {13.5, 3.5}}); break;
    case Icon::Rest: lines({{2, 12}, {2, 5}}); lines({{2, 10.5}, {14, 10.5}, {14, 12}}); lines({{5, 8}, {14, 8}, {14, 10}}); circle(4, 7.6, 0.8); break;
    case Icon::General: circle(8, 5.4, 2.9); lines({{2.5, 14}, {4, 10.5}, {12, 10.5}, {13.5, 14}}); lines({{4.2, 4}, {11.8, 4}}); break;
    case Icon::Globe: circle(8, 8, 6.2); gc.DrawEllipse(X(5.2), Y(1.8), 5.6 * s, 12.4 * s); lines({{1.8, 8}, {14.2, 8}}); break;
    case Icon::Folder: lines({{2, 13}, {2, 3.5}, {6.5, 3.5}, {8, 5.5}, {14, 5.5}, {14, 13}}, true); break;
    case Icon::Table: box(2, 3, 12, 10.5); lines({{2, 6.5}, {14, 6.5}}); lines({{2, 10}, {14, 10}}); lines({{6.5, 3}, {6.5, 13.5}}); break;
    case Icon::Target: circle(8, 8, 5); lines({{8, 1.5}, {8, 14.5}}); lines({{1.5, 8}, {14.5, 8}}); break;
    case Icon::Book: lines({{8, 4}, {3, 2.8}, {3, 12}, {8, 13.4}, {13, 12}, {13, 2.8}}, true); lines({{8, 4}, {8, 13.4}}); break;
    case Icon::Shield: lines({{8, 2}, {13, 4}, {12.4, 9.5}, {8, 14}, {3.6, 9.5}, {3, 4}}, true); break;
  }
}

}  // namespace general::ui

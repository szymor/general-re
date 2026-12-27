#include "client/ui/theme.h"

#include <wx/modalhook.h>
#include <wx/dcbuffer.h>
#include <wx/image.h>
#include <wx/mstream.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <memory>
#include <tuple>

#include "client/core/texts.h"

namespace general {
std::map<std::string, std::string> embeddedPictures();  // made by CMake from assets/
}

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

wxImage embeddedPicture(const std::string& name) {
  static const auto files = embeddedPictures();
  const auto found = files.find(name);
  if (found == files.end()) return {};
  wxMemoryInputStream stream(found->second.data(), found->second.size());
  return wxImage(stream);
}

namespace {

// Same order as enum Icon.
constexpr const char* kIcons[] = {"", "next", "help", "computer", "exit", "save", "options", "back", "new", "folder", "table", "people", "globe", "graph", "clear", "refresh", "warning",
                                  "delighted", "pleased", "sad", "angry", "crushed",
                                  "landscape", "territory", "door", "question", "flag", "bin", "chart", "tent", "helmet"};
static_assert(std::size(kIcons) == static_cast<std::size_t>(Icon::Helmet) + 1);

wxBitmap makeIcon(Icon icon, int pixels, double scale, const wxColour& ink, bool active) {
  auto image = embeddedPicture(std::string("icon_") + kIcons[static_cast<int>(icon)]);
  if (!image.IsOk()) return {};
  image.Rescale(pixels, pixels, wxIMAGE_QUALITY_HIGH);
  if (isLarge(icon)) {
    // One-colour shapes, which take the colour of the text.
    image.SetRGB(wxRect(0, 0, pixels, pixels), ink.Red(), ink.Green(), ink.Blue());
  } else if (!active) {
    image = image.ConvertToGreyscale();
    auto* alpha = image.GetAlpha();
    for (int i = 0; alpha != nullptr && i < pixels * pixels; ++i) alpha[i] /= 2;
  }
  return wxBitmap(image, wxBITMAP_SCREEN_DEPTH, scale);
}

}  // namespace

void drawIcon(wxGraphicsContext& gc, const wxWindow* window, Icon icon, const wxRect2DDouble& area, const wxColour& ink, bool active) {
  if (icon == Icon::None) return;
  const double scale = window->GetContentScaleFactor();
  const int pixels = std::max(1, wxRound(area.m_width * scale));
  static std::map<std::tuple<Icon, int, unsigned, bool>, wxBitmap> made;
  auto& bitmap = made[{icon, pixels, ink.GetRGB(), active}];
  if (!bitmap.IsOk()) bitmap = makeIcon(icon, pixels, scale, ink, active);
  if (bitmap.IsOk()) gc.DrawBitmap(bitmap, area.m_x, area.m_y, area.m_width, area.m_height);
}

}  // namespace general::ui

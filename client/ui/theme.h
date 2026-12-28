#pragma once
#include <wx/graphics.h>
#include <wx/wx.h>

#include <string>

namespace general::ui {

inline wxString w(const std::string& text) { return wxString::FromUTF8(text.c_str(), text.size()); }
inline std::string u(const wxString& text) { return std::string(text.utf8_str()); }

// One set of colours on every system, whatever theme it uses.
namespace colour {
inline const wxColour paper{250, 249, 245}, ink{32, 34, 40}, quiet{120, 122, 128}, line{196, 194, 186}, navy{24, 40, 104},
    accent{46, 92, 160}, accentLight{221, 232, 247}, good{0, 112, 48}, bad{190, 24, 24}, money{128, 100, 0}, info{24, 72, 184},
    science{16, 32, 128}, skyTop{122, 146, 176}, skyBottom{232, 206, 164}, shadow{0, 0, 0, 70}, button{240, 238, 230}, field{255, 255, 255};
}

wxFont font(const wxWindow* window, double size = 1.0, bool bold = false);
wxColour countryColour(int country);

// A picture from assets/, by its name without the ending.
wxImage embeddedPicture(const std::string& name);

// Coloured icons, and from Landscape on the shapes for large buttons; see kIcons and client/CMakeLists.txt.
enum class Icon { None, Next, Help, Computer, Exit, Save, Options, Back, New, Folder, Table, People, Globe, Graph, Clear, Refresh, Warning,
                  Delighted, Pleased, Sad, Angry, Crushed,  // a country's attitude
                  Landscape, Territory, Door, Question, Flag, Bin, Chart, Tent, Helmet };
constexpr bool isLarge(Icon icon) { return icon >= Icon::Landscape; }
void drawIcon(wxGraphicsContext& gc, const wxWindow* window, Icon icon, const wxRect2DDouble& area, const wxColour& ink, bool active);

// Splits a text into lines no wider than `width`; \n always starts a new one.
wxArrayString wrapText(wxDC& dc, const wxString& text, int width);

// Whether a dialog or a menu is open, whose code would not survive a change of page.
bool isModal();
struct ModalScope {
  ModalScope();
  ~ModalScope();
};
bool ask(wxWindow* parent, const std::string& text, bool noIsDefault = false);
void tell(wxWindow* parent, const std::string& text);

// Base of the window's pages: the sky-coloured background.
class Page : public wxPanel {
public:
  explicit Page(wxWindow* parent);

  // Paints the part of the background that starts at offset; the sky unless a page has a picture.
  virtual void background(wxDC& dc, const wxPoint& offset, const wxSize& size);

protected:
  virtual void decorate(wxDC&) {}  // drawn over the background
};

// A white sheet with a shadow and an optional title above it. Put controls into body().
class Card : public wxPanel {
public:
  explicit Card(wxWindow* parent, const std::string& title = {});
  wxSizer* body() { return body_; }
  void setTitle(const std::string& title, const wxColour& ink = colour::ink);
  wxRect sheet() const;

private:
  int titleHeight() const;
  std::string title_;
  wxColour titleInk_ = colour::ink;
  wxBoxSizer* body_;
};

// A page's background from top to bottom.
void paintSky(wxDC& dc, const wxWindow* page, const wxPoint& offset, const wxSize& size, const wxColour& top = colour::skyTop, const wxColour& bottom = colour::skyBottom);

// Paints what lies behind a control: the sheet of a card or the sky of a page.
void paintBehind(wxDC& dc, wxWindow* window);

}  // namespace general::ui

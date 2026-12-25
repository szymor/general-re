#include <wx/image.h>

#include "client/ui/frame.h"

namespace {

class App : public wxApp {
public:
  bool OnInit() override {
    SetAppName("general");
    wxInitAllImageHandlers();
    (new general::ui::MainFrame)->Show();
    return true;
  }
  bool OnExceptionInMainLoop() override {
    try {
      throw;
    } catch (const std::exception& e) {
      general::ui::tell(GetTopWindow(), e.what());
    }
    return true;
  }
};

}  // namespace

wxIMPLEMENT_APP(App);

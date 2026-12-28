#include <wx/menu.h>

#include <algorithm>

#include "client/core/orders.h"
#include "client/core/texts.h"
#include "client/ui/game_pages.h"
#include "engine/battle.h"
#include "engine/game.h"
#include "engine/orders.h"

namespace general::ui {
namespace {

// The same steps as in the original.
Icon attitudeFace(int attitude) {
  return attitude >= 80 ? Icon::Delighted : attitude >= 60 ? Icon::Pleased : attitude >= 40 ? Icon::Sad : attitude >= 20 ? Icon::Angry : Icon::Crushed;
}

class BordersTab : public TabPage {
public:
  BordersTab(wxWindow* parent, GamePage& game) : TabPage(parent, game) {
    auto* all = new wxBoxSizer(wxHORIZONTAL);
    auto* left = new wxBoxSizer(wxVERTICAL);
    auto* list = new Card(this, tr("borders.countries"));
    countries_ = new Table(list, {{tr("column.country"), 6}, {tr("column.area"), 4, true}, {tr("column.people"), 5, true}, {"", 2}, {"", 2}});
    countries_->keepSelection(false);
    list->body()->Add(countries_, 1, wxEXPAND);
    left->Add(list, 5, wxEXPAND | wxBOTTOM, FromDIP(kGap));
    auto* staff = new Card(this, tr("borders.generals"));
    generals_ = new Table(staff, {{tr("column.name"), 12}, {tr("column.age"), 6, true}, {tr("column.speed"), 9, true}, {tr("column.grade"), 8, true},
                                  {tr("column.skill"), 9, true}, {tr("column.morale"), 7, true}, {tr("column.orders"), 17}, {tr("column.soldiers"), 9, true}});
    generals_->onSelect = [this](int) { showArmy(); };
    generals_->onMenu = [this](int row) { menu(row, true); };
    generals_->onDouble = [this](int row, int) { menu(row, true); };
    staff->body()->Add(generals_, 1, wxEXPAND);
    left->Add(staff, 4, wxEXPAND | wxBOTTOM, FromDIP(kGap));

    army_ = new Card(this, tr("borders.order"));
    auto* orders = new wxBoxSizer(wxHORIZONTAL);
    const auto button = [&](const std::string& text, const char* tip, std::function<void()> action) {
      auto* b = new Button(army_, text, Icon::None, std::move(action), Button::Look::Small);
      b->SetToolTip(w(tr(tip)));
      orders->Add(b, 1, wxRIGHT, FromDIP(4));
      return b;
    };
    restButton_ = button(tr("duty.2"), "duty.2.tip", [this] { order(Duty::Rest, 0); });
    studyButton_ = button(tr("duty.3"), "duty.3.tip", [this] { order(Duty::Study, 0); });
    defendButton_ = button(tr("borders.defend"), "duty.0.tip", [this] { order(Duty::Defend, me()); });
    attackButton_ = button(tr("borders.attack"), "duty.1.tip", [this] { if (chosen() != nullptr) menu(generals_->selected(), false); });
    dismiss_ = button(tr("borders.dismiss"), "borders.dismiss.tip", [this] { dismiss(); });
    army_->body()->Add(orders, 0, wxEXPAND | wxBOTTOM, FromDIP(6));
    auto* amount = new wxBoxSizer(wxHORIZONTAL);
    amount->Add(new Label(army_, tr("column.soldiers"), 1.0, true), 0, wxALIGN_CENTRE_VERTICAL | wxLEFT | wxRIGHT, FromDIP(4));
    slider_ = new Slider(army_, 0, 0, 0, [this] { setSoldiers(slider_->value()); });
    field_ = new NumberField(army_, [this] { setSoldiers(field_->value(), true); });
    most_ = new Button(army_, tr("max"), Icon::None, [this] { setSoldiers(9'999'999); }, Button::Look::Small);
    most_->SetToolTip(w(tr("max.tip")));
    amount->Add(slider_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(4));
    amount->Add(field_, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(4));
    amount->Add(most_, 0, wxALIGN_CENTRE_VERTICAL);
    army_->body()->Add(amount, 0, wxEXPAND | wxBOTTOM, FromDIP(4));
    capture_ = new Label(army_, "");
    capture_->wrap();
    capture_->SetMinSize(FromDIP(wxSize(-1, 40)));
    army_->body()->Add(capture_, 0, wxEXPAND);
    left->Add(army_, 0, wxEXPAND);
    all->Add(left, 1, wxEXPAND | wxRIGHT, FromDIP(12));

    right_ = new wxBoxSizer(wxVERTICAL);
    map_ = new MapView(this);
    map_->setTip(tr("borders.map.tip"));
    map_->SetCursor(wxCURSOR_HAND);
    map_->onClick = [this](int country) { clickCountry(country); };
    right_->Add(map_, 1, wxEXPAND | wxBOTTOM, FromDIP(6));
    auto* views = new wxBoxSizer(wxHORIZONTAL);
    home_ = new Label(this, "", 1.1, true);
    views->Add(home_, 1, wxALIGN_CENTRE_VERTICAL);
    names_ = new Toggle(this, tr("borders.names"), game_.frame().settings.flag("map_names", true), false, [this] {
      game_.frame().settings.set("map_names", names_->on());
      map_->showNames(names_->on());
    });
    map_->showNames(names_->on());
    views->Add(names_, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT, FromDIP(8));
    // Only Training shows more than the neighbours, as in the original.
    const bool training = state().difficulty == Difficulty::Training;
    world_ = new Toggle(this, tr("borders.world"), training && game_.frame().settings.flag("whole_world", false), false, [this] {
      game_.frame().settings.set("whole_world", world_->on());
      showMap();
    });
    world_->Show(training);
    views->Add(world_, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT, FromDIP(12));
    right_->Add(views, 0, wxEXPAND | wxBOTTOM, FromDIP(6));
    auto* wide = new wxBoxSizer(wxHORIZONTAL);
    rest_ = new Button(this, tr("borders.rest.all"), Icon::Tent, [this] {
      restAllGenerals(player());
      game_.refresh();
    });
    wide->Add(rest_, 1);
    if (training) wide->Add(new Button(this, tr("graphs"), Icon::Chart, [this] { game_.frame().showGraphs(); }), 1, wxLEFT, FromDIP(4));
    right_->Add(wide, 0, wxEXPAND);
    all->Add(right_, 0, wxEXPAND);
    SetSizer(all);
    // The map is square: as large as the height allows, as long as the tables have enough room.
    Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
      const auto size = GetClientSize();
      right_->SetMinSize(std::clamp(size.y - FromDIP(90), FromDIP(260), std::max(FromDIP(260), size.x - FromDIP(630))), -1);
      e.Skip();
    });
    showMap();
  }
  int mostWidth() const override { return 0; }

  void refresh() override {
    std::vector<std::vector<TableCell>> rows;
    const auto& s = state();
    const auto country = [&](int c, bool known) {
      const auto& k = s.country(c);
      const auto ink = known ? colour::ink : colour::quiet;
      std::vector<TableCell> row{{countryName(s, c), ink, c == me()}, {known ? std::to_string(k.area) : "…", ink}, {known ? std::to_string(k.population()) : "…", ink}, {}, {}};
      if (known && c != me()) row[3].face = attitudeFace(s.relation(c, me()).attitude);
      row[4].swatch = countryColour(c);
      rows.push_back(std::move(row));
    };
    country(me(), true);
    for (bool neighbours : {true, false})
      for (int c = 1; c <= s.countryCount; ++c)
        if (c != me() && s.country(c).alive && s.relation(me(), c).neighbour == neighbours) country(c, neighbours);
    countries_->setRows(std::move(rows));

    slots_.clear();
    rows.clear();
    for (int i = 0; i < kGeneralsPerCountry; ++i) {
      const int slot = generalSlot(me(), i);
      const auto& g = s.general(slot);
      if (g.owner != me()) continue;
      slots_.push_back(slot);
      const bool attacks = g.duty == Duty::Attack;
      rows.push_back({{generalName(s, slot), colour::ink, true},
                      {std::to_string(g.age), g.age > 60 ? colour::bad : colour::ink},
                      {std::to_string(g.speed)},
                      {std::to_string(g.grade)},
                      {std::to_string(g.skill)},
                      {std::to_string(g.morale), g.morale >= 100 ? colour::good : colour::ink},
                      {attacks ? tr("duty.on", countryName(s, g.target)) : tr("duty." + std::to_string(static_cast<int>(g.duty))), attacks ? colour::bad : colour::ink, attacks},
                      {attacks ? std::to_string(total(s.relation(me(), g.target).troops)) : g.duty == Duty::Defend && g.target == me() ? std::to_string(soldiersAtHome(s, me())) : ""}});
    }
    if (slots_.empty()) rows.push_back({{tr("borders.no.generals"), colour::quiet}});
    generals_->setRows(std::move(rows));
    if (generals_->selected() < 0 && !slots_.empty()) generals_->select(0);
    rest_->Enable(!slots_.empty());
    showArmy();
  }

private:
  const General* chosen() const {
    const int row = generals_->selected();
    return row >= 0 && row < static_cast<int>(slots_.size()) ? &state().general(slots_[static_cast<std::size_t>(row)]) : nullptr;
  }

  void showMap() {
    std::vector<bool> visible(kMaxCountries + 1, world_->on());
    visible[static_cast<std::size_t>(me())] = true;
    for (int c = 1; c <= state().countryCount; ++c)
      if (state().relation(me(), c).neighbour) visible[static_cast<std::size_t>(c)] = true;
    map_->show(state(), std::move(visible), game_.session().oldOwners);
    map_->setHome(me());
    map_->highlight(me());
  }

  void showArmy(bool typing = false) {
    const auto* g = chosen();
    const auto& s = state();
    const bool attacks = g != nullptr && g->duty == Duty::Attack;
    const int home = soldiersAtHome(s, me()), army = attacks ? total(s.relation(me(), g->target).troops) : 0;
    for (const auto& [button, duty] : {std::pair{restButton_, Duty::Rest}, {studyButton_, Duty::Study}, {defendButton_, Duty::Defend}, {attackButton_, Duty::Attack}}) {
      button->Enable(g != nullptr);
      button->setPressed(g != nullptr && g->duty == duty);
    }
    dismiss_->Enable(g != nullptr);
    slider_->Enable(attacks);
    field_->Enable(attacks);
    most_->Enable(attacks);
    slider_->setRange(0, attacks ? home + army : 0);
    slider_->set(army);
    if (!typing) field_->set(army);
    home_->set(tr("borders.home", home), home == 0 ? colour::bad : colour::good);
    const auto name = g == nullptr ? std::string() : generalName(s, slots_[static_cast<std::size_t>(generals_->selected())]);
    army_->setTitle(g == nullptr ? tr("borders.order") : attacks ? name + ": " + tr("duty.on", countryName(s, g->target)) : tr("borders.order.for", name));
    if (attacks) capture_->set(army > 0 ? tr("borders.capture", cellsCaptured(g->speed, army)) : tr("borders.empty"), army > 0 ? colour::ink : colour::bad);
    else capture_->set(tr(g == nullptr ? "borders.hire" : "borders.not.attacking"), colour::quiet);
  }

  void order(Duty duty, int target) {
    if (chosen() == nullptr) return;
    orderGeneral(player(), slots_[static_cast<std::size_t>(generals_->selected())], duty, target);
    game_.refresh();
  }

  void dismiss() {
    if (chosen() == nullptr) return;
    const int slot = slots_[static_cast<std::size_t>(generals_->selected())];
    if (!ask(this, tr("ask.dismiss", generalName(state(), slot)))) return;
    dismissGeneral(player(), slot);
    game_.refresh();
  }

  // Sends the chosen general against a neighbour, or lets him defend his own country.
  void clickCountry(int country) {
    const auto* g = chosen();
    if (g == nullptr) return;
    if (country == me()) return order(Duty::Defend, me());
    if (!state().relation(me(), country).neighbour) return;
    if (g->duty == Duty::Attack && g->target == country) return;
    // Another general may already be there, and would lose his army.
    const int other = state().relation(me(), country).general;
    if (other != 0 && !ask(this, tr("ask.replace", generalName(state(), other), countryName(state(), country)))) return;
    order(Duty::Attack, country);
  }

  void setSoldiers(int n, bool typing = false) {
    const auto* g = chosen();
    if (g == nullptr || g->duty != Duty::Attack) return;
    const int most = soldiersAtHome(state(), me()) + total(state().relation(me(), g->target).troops);
    setArmy(player(), g->target, std::min(n, most));
    const bool over = n > most;
    game_.refresh();
    if (typing && !over) {
      // Keep what the player types; refresh() has written the same number.
      field_->SetInsertionPointEnd();
    }
  }

  // All orders for a general, or only the countries he can attack.
  void menu(int row, bool whole) {
    if (row >= static_cast<int>(slots_.size())) return game_.go(4);
    wxMenu menu;
    enum { Rest = 1, Study, Defend, Dismiss, On = 100 };
    if (whole) {
      menu.Append(Rest, w(tr("duty.2")));
      menu.Append(Study, w(tr("duty.3")));
      menu.Append(Defend, w(tr("duty.0")));
      menu.AppendSeparator();
    }
    for (int c = 1; c <= state().countryCount; ++c)
      if (c != me() && state().relation(me(), c).neighbour) menu.Append(On + c, w(tr("duty.on", countryName(state(), c))));
    if (whole) {
      menu.AppendSeparator();
      menu.Append(Dismiss, w(tr("borders.dismiss")));
    }
    const int choice = [&] {
      const ModalScope open;
      return GetPopupMenuSelectionFromUser(menu);
    }();
    if (choice == wxID_NONE) return;
    if (choice == Dismiss) dismiss();
    else if (choice > On) clickCountry(choice - On);
    else if (choice == Defend) order(Duty::Defend, me());
    else order(choice == Rest ? Duty::Rest : Duty::Study, 0);
  }

  Table *countries_, *generals_;
  MapView* map_;
  Toggle *world_, *names_;
  Card* army_;
  Label *capture_, *home_;
  wxSizer* right_;
  Slider* slider_;
  NumberField* field_;
  Button *restButton_, *studyButton_, *defendButton_, *attackButton_, *dismiss_, *most_, *rest_;
  std::vector<int> slots_;
};

class GeneralsTab : public TabPage {
public:
  GeneralsTab(wxWindow* parent, GamePage& game) : TabPage(parent, game) {
    auto* all = new wxBoxSizer(wxHORIZONTAL);
    auto* left = new Card(this, tr("hire.title"));
    const auto limits = hiringLimits(state().rules);
    const auto quality = [&](const char* key, int low, int high, int value, Slider*& slider, Label*& label) {
      auto* row = new wxBoxSizer(wxHORIZONTAL);
      auto* name = new Label(left, tr(key), 1.1, true);
      row->Add(name, 1, wxALIGN_CENTRE_VERTICAL);
      label = new Label(left, "", 1.1, true, Label::Align::Right);
      label->SetMinSize(FromDIP(wxSize(60, 22)));
      row->Add(label, 0);
      left->body()->Add(row, 0, wxEXPAND | wxTOP | wxLEFT | wxRIGHT, FromDIP(8));
      slider = new Slider(left, low, high, value, [this] { refresh(); });
      left->body()->Add(slider, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(8));
    };
    quality("hire.age", limits.minAge, limits.maxAge, 20, age_, ageText_);
    quality("hire.skill", limits.minSkill, limits.maxSkill, 1, skill_, skillText_);
    quality("hire.grade", limits.minGrade, limits.maxGrade, 2, grade_, gradeText_);
    quality("hire.speed", limits.minSpeed, limits.maxSpeed, 10, speed_, speedText_);
    left->body()->Add(new Label(left, tr("hire.name"), 1.1, true), 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(8));
    name_ = textField(left, "");
    name_->SetHint(w(tr("hire.default")));
    name_->SetMaxLength(30);
    left->body()->Add(name_, 0, wxEXPAND | wxALL, FromDIP(8));
    price_ = new Label(left, "", 1.5, true, Label::Align::Centre);
    left->body()->Add(price_, 0, wxEXPAND | wxALL, FromDIP(8));
    hire_ = new Button(left, tr("hire.hire"), Icon::Helmet, [this] { hire(); }, Button::Look::Tall);
    left->body()->Add(hire_, 0, wxALIGN_CENTRE | wxBOTTOM, FromDIP(8));
    count_ = new Label(left, "", 1.0, false, Label::Align::Centre);
    left->body()->Add(count_, 0, wxEXPAND);
    all->Add(left, 1, wxEXPAND | wxRIGHT, FromDIP(kGap));
    auto* right = new Card(this, tr("hire.help.title"));
    auto* text = new TextView(right);
    text->setLines({{tr("hire.help")}});
    right->body()->Add(text, 1, wxEXPAND);
    all->Add(right, 1, wxEXPAND);
    SetSizer(all);
  }

  void refresh() override {
    ageText_->set(std::to_string(age_->value()));
    skillText_->set(std::to_string(skill_->value()));
    gradeText_->set(std::to_string(grade_->value()));
    speedText_->set(std::to_string(speed_->value()));
    const int price = generalPrice(state().map.width, state().countryCount, age_->value(), skill_->value(), grade_->value(), speed_->value());
    const int have = state().generalCount(me()), most = maxGenerals(state(), me());
    price_->set(tr("hire.price", money(price)), price > own().money ? colour::bad : colour::good);
    count_->set(tr("hire.count", have, most), have >= most ? colour::bad : colour::quiet);
    hire_->Enable(price <= own().money && have < most);
  }

private:
  void hire() {
    int slot = 0;
    for (int i = kGeneralsPerCountry - 1; i >= 0; --i)
      if (state().general(generalSlot(me(), i)).owner == 0) slot = generalSlot(me(), i);
    if (!give({OrderType::HireGeneral, {age_->value(), skill_->value(), grade_->value(), speed_->value()}})) return;
    const auto name = u(name_->GetValue().Trim().Trim(false));
    if (!name.empty()) player().name(slot, name);
    name_->Clear();
    tell(this, tr("hire.done", generalName(state(), slot)));
  }

  Slider *age_, *skill_, *grade_, *speed_;
  Label *ageText_, *skillText_, *gradeText_, *speedText_, *price_, *count_;
  wxTextCtrl* name_;
  Button* hire_;
};

}  // namespace

TabPage* makeBordersTab(wxWindow* parent, GamePage& game) { return new BordersTab(parent, game); }
TabPage* makeGeneralsTab(wxWindow* parent, GamePage& game) { return new GeneralsTab(parent, game); }

}  // namespace general::ui

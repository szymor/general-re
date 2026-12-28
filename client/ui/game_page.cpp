#include "client/ui/game_pages.h"

#include <wx/menu.h>
#include <wx/numdlg.h>

#include <algorithm>

#include "client/core/orders.h"
#include "client/core/texts.h"
#include "engine/economy.h"
#include "engine/orders.h"

namespace general::ui {

GameState& TabPage::state() const { return game_.session().state; }
int TabPage::me() const { return game_.session().current; }
Country& TabPage::own() const { return state().country(me()); }
Player TabPage::player() const { return game_.session().player(); }

bool TabPage::give(const Order& order) {
  const auto result = player().give(order);
  if (result != OrderResult::Ok) tell(this, tr("refused." + std::to_string(static_cast<int>(result))));
  game_.refresh();
  return result == OrderResult::Ok;
}

std::string money(int amount) {
  auto digits = std::to_string(amount < 0 ? -static_cast<long long>(amount) : amount);
  for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) digits.insert(static_cast<std::size_t>(i), "\u00a0");
  return (amount < 0 ? "–$" : "$") + digits;
}

std::string wageWarning(const GameState& state, int country) {
  const auto f = forecast(state, country);
  if (f.unpaidScientists && f.unpaidSoldiers) return tr("wages.warning.both");
  if (f.unpaidScientists) return tr("wages.warning.scientists");
  if (f.unpaidSoldiers) return tr("wages.warning.soldiers");
  return {};
}

NumberField::NumberField(wxWindow* parent, std::function<void()> changed)
    : wxTextCtrl(parent, wxID_ANY, "0", wxDefaultPosition, wxDefaultSize, wxTE_RIGHT) {
  SetBackgroundColour(colour::field);
  SetForegroundColour(colour::ink);
  SetMaxLength(9);
  SetMinSize(wxSize(FromDIP(78), -1));
  Bind(wxEVT_CHAR, [](wxKeyEvent& e) {
    const auto key = e.GetUnicodeKey();
    if (key == WXK_NONE || key < 32 || key == WXK_DELETE || (key >= '0' && key <= '9') || e.HasModifiers()) e.Skip();
  });
  Bind(wxEVT_TEXT, [this, changed](wxCommandEvent&) { if (!own_) changed(); });
}

int NumberField::value() const {
  long v = 0;
  return GetValue().ToLong(&v) ? static_cast<int>(std::clamp(v, 0L, 999'999'999L)) : 0;
}

void NumberField::set(int value) {
  own_ = true;
  ChangeValue(wxString::Format("%d", value));
  own_ = false;
}

wxWindow* makeGamePage(MainFrame& frame) { return new GamePage(frame); }

GamePage::GamePage(MainFrame& frame) : Page(&frame), frame_(frame), timer_(this) {
  auto& mark = frame.turnMark;
  const bool sameTurn = mark.started != 0 && mark.year == session().state.year && mark.country == session().current;
  if (!sameTurn) mark = {session().state.year, session().current, wxGetUTCTime(), 0};
  auto* all = new wxBoxSizer(wxVERTICAL);
  auto* book = new wxBoxSizer(wxVERTICAL);
  const bool network = frame.isNetworkGame();
  std::vector<std::string> names;
  const auto tab = [&](const std::string& topic, TabPage* page) {
    pages_.push_back(page);
    page->Hide();
    book->Add(page, 1, wxEXPAND);
    names.push_back(tr("tab." + topic));
    topics_.push_back(topic);
  };
  tab("information", makeInformationTab(this, *this));
  // In a network game, somebody whose country has fallen may stay and watch.
  if (session().state.country(session().current).alive) {
    tab("economy", makeEconomyTab(this, *this));
    tab("science", makeScienceTab(this, *this));
    tab("borders", makeBordersTab(this, *this));
    tab("generals", makeGeneralsTab(this, *this));
  }
  if (network) tab("players", makePlayersTab(this, *this, company_));
  auto* top = new wxBoxSizer(wxHORIZONTAL);
  menu_ = new Button(this, tr("game.menu"), Icon::Options, [this] { menu(); });
  top->Add(menu_, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(12));
  tabs_ = new Tabs(this, names, [this](int index) {
    for (std::size_t i = 0; i < pages_.size(); ++i) pages_[i]->Show(static_cast<int>(i) == index);
    pages_[static_cast<std::size_t>(index)]->refresh();
    frame_.settings.set("tab", index);
    frame_.turnMark.tab = index;
    frame_.helpTopic = topics_[static_cast<std::size_t>(index)] == "players" ? "network" : topics_[static_cast<std::size_t>(index)];
    if (fit_) fit_();
    Layout();
  });
  top->Add(tabs_, 0, wxALIGN_BOTTOM);
  top->AddStretchSpacer();
  next_ = new Button(this, tr("game.next"), Icon::None, [this] { finish(); }, Button::Look::Main);
  next_->SetFont(font(this, 1.2, true));
  next_->SetMinSize(FromDIP(wxSize(150, 42)));
  next_->SetToolTip(w(tr("game.next.tip")));
  top->Add(next_, 0, wxALIGN_CENTRE_VERTICAL);
  all->Add(top, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(8));
  // On a large screen, pages stay readable instead of stretching; a map uses all the room.
  auto* middle = new wxBoxSizer(wxHORIZONTAL);
  auto* margins = middle->AddSpacer(0);
  middle->Add(book, 1, wxEXPAND);
  auto* right = middle->AddSpacer(0);
  all->Add(middle, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(8));
  fit_ = [this, margins, right] {
    const int most = pages_[static_cast<std::size_t>(tabs_->selected())]->mostWidth();
    const int spare = most == 0 ? 0 : std::max(0, (GetClientSize().x - FromDIP(16) - FromDIP(most)) / 2);
    margins->SetMinSize(spare, 0);
    right->SetMinSize(spare, 0);
  };
  Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
    fit_();
    e.Skip();
  });

  auto* status = new wxBoxSizer(wxHORIZONTAL);
  const auto field = [&](int weight, const char* tip) {
    auto* label = new Label(this, "", 0.95, true, Label::Align::Centre);
    label->framed();
    label->SetMinSize(FromDIP(wxSize(60, 24)));
    if (*tip != 0) label->SetToolTip(w(tr(tip)));
    status->Add(label, weight, wxEXPAND | wxRIGHT, FromDIP(3));
    return label;
  };
  year_ = field(2, "status.year");
  country_ = field(3, "status.country");
  ruler_ = field(4, "status.ruler");
  money_ = field(3, "status.money");
  levels_ = field(4, "status.levels");
  time_ = field(2, "status.time");
  all->Add(status, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM | wxTOP, FromDIP(6));
  SetSizer(all);
  Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
    showTime();
  });
  timer_.Start(1000);
  if (network) time_->SetToolTip(w(tr("status.time.net")));
  showTime();
  refresh();
  if (network) showTurn();
  tabs_->select(sameTurn ? mark.tab : frame.settings.flag("remember_tab", false) ? frame.settings.number("tab", 0) : 0);
}

void GamePage::showTime() {
  if (frame_.isNetworkGame()) {
    const auto& client = *frame_.network;
    if (client.isLost()) return time_->set(tr("net.lost.short"), colour::bad);
    if (client.turn.processing) return time_->set(tr("net.processing"), colour::accent);
    if (client.turn.paused) return time_->set(tr("net.paused"), colour::accent);
    if (client.turn.limited) return time_->set(clockText(client.secondsLeft()), client.secondsLeft() < 30 ? colour::bad : colour::ink);
  }
  time_->set(clockText(static_cast<int>(wxGetUTCTime() - frame_.turnMark.started)));
}

void GamePage::showTurn() {
  const auto& client = *frame_.network;
  const bool alive = session().state.country(session().current).alive, finished = client.hasFinished();
  next_->setLabel(tr(finished ? "net.take.back" : "game.next"));
  next_->Enable(alive && !client.isLost() && !client.turn.processing);
  // Orders are over until the turn is taken back.
  for (std::size_t i = 1; i + 1 < pages_.size(); ++i) pages_[i]->Enable(!finished && !client.turn.processing);
  company_->refreshPlayers();
  showTime();
  Layout();
}

bool GamePage::isWriting() const { return company_ != nullptr && company_->isWriting(); }
void GamePage::write() {
  go(static_cast<int>(pages_.size()) - 1);
  company_->write();
}

void GamePage::changed(NetworkClient::Change change) {
  using Change = NetworkClient::Change;
  if (change == Change::Chat) {
    company_->refreshChat();
    if (tabs_->selected() != static_cast<int>(pages_.size()) - 1) tabs_->mark(static_cast<int>(pages_.size()) - 1);
    return;
  }
  if (change == Change::Corrected) refresh();
  if (change == Change::Room) pages_.back()->refresh();
  showTurn();
}

void GamePage::refresh() {
  const auto& s = session().state;
  const auto& c = s.country(session().current);
  year_->set(tr("year", s.year));
  country_->set(countryName(s, session().current));
  ruler_->set(c.ruler);
  money_->set(money(c.money), colour::good);
  std::string levels;
  for (const auto& science : c.sciences) levels += (levels.empty() ? "" : " : ") + std::to_string(science.level);
  levels_->set(levels, colour::science);
  for (auto* page : pages_)
    if (page->IsShown()) page->refresh();
}

void GamePage::finish() {
  if (frame_.isNetworkGame() && frame_.network->hasFinished()) return frame_.endTurn();
  const auto& s = session().state;
  const auto& c = s.country(session().current);
  if (c.sown == 0 && sowable(c) > 0 && !ask(this, tr("ask.sow"))) return go(1);
  if (const auto warning = wageWarning(s, session().current); !warning.empty() && !ask(this, warning + "\n\n" + tr("ask.wages"))) return go(1);
  frame_.endTurn();
}

bool GamePage::canPass() const {
  if (!frame_.isNetworkGame()) return true;
  return next_->IsEnabled() && !frame_.network->hasFinished();
}

void GamePage::menu() {
  enum { Pass = 1, Save, Help, Options, Leave };
  wxMenu menu;
  menu.Append(Pass, w(tr("game.pass")))->Enable(canPass());
  menu.AppendSeparator();
  if (!frame_.isNetworkGame()) menu.Append(Save, w(tr("game.save") + "\tCtrl+S"));
  menu.Append(Options, w(tr("start.options")));
  menu.Append(Help, w(tr("help") + "\tF1"));
  menu.AppendSeparator();
  menu.Append(Leave, w(tr("game.exit.tip")));
  const int choice = [&] {
    const ModalScope open;
    return GetPopupMenuSelectionFromUser(menu, menu_->GetPosition() + wxPoint(0, menu_->GetSize().y));
  }();
  switch (choice) {
    case Pass: return pass();
    case Save: frame_.saveGame(); return;
    case Options: return frame_.showGameOptions();
    case Help: return frame_.showHelp(frame_.helpTopic);
    case Leave: return frame_.leaveGame();
    default: return;
  }
}

void GamePage::pass() {
  if (frame_.isNetworkGame()) {
    if (ask(this, tr("ask.pass", scriptTitle(frame_.network->room.options.script)))) frame_.network->pass();
    return;
  }
  if (!ask(this, tr("ask.pass", scriptTitle(frame_.computerScript())))) return;
  std::string error;
  {
    const wxBusyCursor busy;
    error = session().letComputerPlay(frame_.library, frame_.computerScript());
  }
  if (!error.empty()) {
    tell(this, tr("error.script", error));
    return refresh();
  }
  frame_.endTurn();
}

// --- Information ---

namespace {

class InformationTab : public TabPage {
public:
  InformationTab(wxWindow* parent, GamePage& game) : TabPage(parent, game) {
    auto* all = new wxBoxSizer(wxVERTICAL);
    auto* top = new wxBoxSizer(wxHORIZONTAL);
    achievements_ = new Card(this, tr("info.achievements"));
    lines_ = new TextView(achievements_);
    achievements_->body()->Add(lines_, 1, wxEXPAND);
    top->Add(achievements_, 5, wxEXPAND | wxRIGHT, FromDIP(kGap));
    auto* battles = new Card(this, tr("info.battles"));
    all_ = new TextView(battles);
    battles->body()->Add(all_, 1, wxEXPAND);
    top->Add(battles, 3, wxEXPAND);
    all->Add(top, 2, wxEXPAND | wxBOTTOM, FromDIP(kGap));

    auto* bottom = new wxBoxSizer(wxHORIZONTAL);
    auto* left = new wxBoxSizer(wxVERTICAL);
    auto* action = new Card(this, tr("info.action"));
    list_ = new Table(action, {{"", 1, false}}, false);
    list_->onSelect = [this](int i) { showBattle(i); };
    action->body()->Add(list_, 1, wxEXPAND);
    left->Add(action, 1, wxEXPAND | wxBOTTOM, FromDIP(kGap));
    auto* charts = new wxBoxSizer(wxHORIZONTAL);
    for (auto** chart : {&army_, &morale_}) {
      auto* card = new Card(this);
      *chart = new Chart(card, tr(chart == &army_ ? "info.army" : "info.morale"));
      card->body()->Add(*chart, 1, wxEXPAND);
      charts->Add(card, 1, wxEXPAND | (chart == &army_ ? wxRIGHT : 0), FromDIP(kGap));
    }
    left->Add(charts, 1, wxEXPAND);
    bottom->Add(left, 1, wxEXPAND | wxRIGHT, FromDIP(kGap));
    auto* report = new Card(this, tr("info.report"));
    report_ = new TextView(report);
    report->body()->Add(report_, 1, wxEXPAND);
    bottom->Add(report, 1, wxEXPAND);
    all->Add(bottom, 3, wxEXPAND);
    SetSizer(all);

    const auto& session = game_.session();
    achievements_->setTitle(state().year == 1 ? tr("info.welcome.title") : tr("info.achievements", state().year - 1));
    if (state().year == 1) lines_->setLines({{tr("info.welcome", own().ruler, countryName(state(), me()), own().area)}});
    else lines_->setLines(yearReport(session, me()));
    all_->setLines(battleList(session, me()));
    battles_ = ownBattles(session, me());
    std::vector<std::vector<TableCell>> rows;
    for (const auto& b : battles_) rows.push_back({{battleSummary(session, b), b.attacker == me() ? colour::ink : colour::bad}});
    list_->setRows(std::move(rows));
    if (battles_.empty()) report_->setLines({{tr(own().alive ? "info.peace" : "info.fallen"), Tone::Quiet}});
    else list_->select(0);
  }

  void refresh() override {}

private:
  void showBattle(int index) {
    const auto& b = battles_[static_cast<std::size_t>(index)];
    report_->setLines(battleReport(game_.session(), b));
    const auto curves = battleCurves(game_.session(), b);
    army_->set(tr("info.army"), {{curves.attackers, countryColour(b.attacker)}, {curves.defenders, countryColour(b.defender)}});
    morale_->set(tr("info.morale"), {{curves.attackerMorale, countryColour(b.attacker)}, {curves.defenderMorale, countryColour(b.defender)}});
  }

  Card* achievements_;
  TextView *lines_, *all_, *report_;
  Table* list_;
  Chart *army_ = nullptr, *morale_ = nullptr;
  std::vector<Battle> battles_;
};

// --- Economy ---

// A number and what can be done with it. The buttons name the amount they will really use, which
// is never more than possible.
class AmountCard : public Card {
public:
  AmountCard(wxWindow* parent, std::function<std::string(int)> note) : Card(parent, " "), note_(std::move(note)) {
    auto* first = new wxBoxSizer(wxHORIZONTAL);
    slider_ = new Slider(this, 0, 0, 0, [this] { field_->set(slider_->value()); explain(); });
    field_ = new NumberField(this, [this] { slider_->set(std::min(field_->value(), max_)); explain(); });
    first->Add(slider_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(4));
    first->Add(field_, 0, wxALIGN_CENTRE_VERTICAL);
    body()->Add(first, 0, wxEXPAND | wxBOTTOM, FromDIP(4));
    second_ = new wxBoxSizer(wxHORIZONTAL);
    text_ = new Label(this, "", 0.95);
    text_->wrap();
    text_->middle();
    text_->SetMinSize(FromDIP(wxSize(60, 36)));
    second_->Add(text_, 1, wxALIGN_CENTRE_VERTICAL | wxLEFT, FromDIP(4));
    body()->Add(second_, 0, wxEXPAND);
    preset(tr("max"), tr("max.tip"), [this] { return max_; });
  }
  void preset(const std::string& label, const std::string& tip, std::function<int()> value) {
    auto* b = new Button(this, label, Icon::None, [this, value] { set(value()); }, Button::Look::Small);
    b->SetToolTip(w(tip));
    second_->Insert(presets_++, b, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(4));
  }
  Button* action(const std::string& key, std::function<void(int)> done) {
    const auto at = actions_.size();
    auto* b = new Button(this, tr(key, 0), Icon::None, [this, at] {
      const int n = std::min(field_->value(), actions_[at].most);
      if (n <= 0) return;
      set(0);
      actions_[at].done(n);
    });
    // As wide as with the largest number, so that nothing moves.
    b->SetMinSize(wxSize(GetTextExtent(w(tr(key, 88888))).x + FromDIP(36), FromDIP(36)));
    b->SetToolTip(w(tr(key + ".tip")));
    second_->Add(b, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT, FromDIP(4));
    actions_.push_back({key, b, std::move(done), 0});
    return b;
  }
  // The largest amount of each action, in the order in which they were added.
  void setMost(const std::vector<int>& most) {
    max_ = 0;
    for (std::size_t i = 0; i < actions_.size(); ++i) max_ = std::max(max_, actions_[i].most = std::max(0, most[i]));
    slider_->setRange(0, max_);
    field_->set(slider_->value());
    explain();
  }
  int max() const { return max_; }
  void set(int value) {
    slider_->set(value);
    field_->set(slider_->value());
    explain();
  }

private:
  void explain() {
    const int n = field_->value();
    text_->set(n > max_ ? tr("economy.most", max_) : note_(n), n > max_ ? colour::bad : colour::quiet);
    for (auto& a : actions_) {
      a.button->setLabel(tr(a.key, std::min(n, a.most)));
      a.button->Enable(n > 0 && a.most > 0);
    }
  }
  struct Action {
    std::string key;
    Button* button;
    std::function<void(int)> done;
    int most;
  };
  std::vector<Action> actions_;
  std::function<std::string(int)> note_;
  Slider* slider_;
  NumberField* field_;
  Label* text_;
  wxBoxSizer* second_;
  std::size_t presets_ = 0;
  int max_ = 0;
};

class EconomyTab : public TabPage {
public:
  EconomyTab(wxWindow* parent, GamePage& game) : TabPage(parent, game) {
    auto* all = new wxBoxSizer(wxHORIZONTAL);
    auto* left = new wxBoxSizer(wxVERTICAL);
    const auto order = [this](OrderType type) { return [this, type](int n) { give({type, {n}}); }; };
    const auto card = [&](std::function<std::string(int)> note) {
      auto* c = new AmountCard(this, std::move(note));
      left->Add(c, 0, wxEXPAND | wxBOTTOM, FromDIP(kGap));
      return c;
    };
    const auto worth = [this](int n, int times) { return money(static_cast<int>(static_cast<double>(n) * own().sciences[Financial].value * times)); };
    sow_ = card([this](int n) {
      return tr("economy.sow.note", static_cast<int>(static_cast<double>(n) * own().sciences[Agrarian].value + 1e-6), own().sown, std::max(own().sown, std::min(own().area, own().peasants)));
    });
    sowButton_ = sow_->action("economy.sow", order(OrderType::Sow));
    trade_ = card([this, worth](int n) { 
      const int sell = own().grain, buy = affordableGrain(own());
      return tr("economy.trade.note", sell, worth(std::min(n, sell), 1), buy, worth(std::min(n, buy), 2));
    });
    trade_->action("economy.sell", [this](int n) {
      // Seed grain sold by mistake cannot be bought back at the same price.
      if (own().sown == 0 && sowable(own()) > 0 && !ask(this, tr("ask.sell"))) return;
      give({OrderType::SellGrain, {n}});
    });
    trade_->action("economy.buy", order(OrderType::BuyGrain));
    scientists_ = card([this](int n) {
      const int most = recruits(false);
      return tr("economy.scientists.note", most, money(std::min(n, most) * kRecruitCost), own().idleScientists);
    });
    scientists_->action("economy.hire", order(OrderType::RecruitScientists));
    scientists_->action("economy.dismiss", [this](int n) {
      if (ask(this, tr("ask.unscientists", n))) give({OrderType::DismissScientists, {n}});
    });
    soldiers_ = card([this](int n) {
      const int most = recruits(true);
      return tr("economy.soldiers.note", most, money(std::min(n, most) * kRecruitCost), soldiersAtHome(state(), me()));
    });
    soldiers_->action("economy.hire", order(OrderType::RecruitSoldiers));
    soldiers_->action("economy.dismiss", [this](int n) {
      if (ask(this, tr("ask.unsoldiers", n))) {
        gatherSoldiers(player());
        give({OrderType::DismissSoldiers, {n}});
      }
    });
    scientists_->preset(tr("economy.payable"), tr("economy.payable.tip"), [this] { return payableRecruits(state(), me(), false); });
    soldiers_->preset(tr("economy.payable"), tr("economy.payable.tip"), [this] { return payableRecruits(state(), me(), true); });
    warning_ = new Card(this, tr("economy.warning"));
    warningText_ = new Label(warning_, "", 1.05, true);
    warningText_->wrap();
    warning_->body()->Add(warningText_, 1, wxEXPAND);
    left->Add(warning_, 1, wxEXPAND);
    all->Add(left, 1, wxEXPAND | wxRIGHT, FromDIP(kGap));

    auto* right = new wxBoxSizer(wxVERTICAL);
    const auto panel = [&](const char* title, const std::vector<std::pair<const char*, Label**>>& rows) {
      auto* card = new Card(this, tr(title));
      auto* table = new wxFlexGridSizer(2, FromDIP(5), FromDIP(8));
      table->AddGrowableCol(0);
      for (const auto& [key, label] : rows) {
        table->Add(new Label(card, tr(key)), 0, wxALIGN_CENTRE_VERTICAL);
        *label = new Label(card, "", 1.0, true, Label::Align::Right);
        (*label)->SetMinSize(FromDIP(wxSize(120, 19)));
        table->Add(*label, 0);
      }
      card->body()->Add(table, 0, wxEXPAND);
      right->Add(card, 0, wxEXPAND | wxBOTTOM, FromDIP(kGap));
    };
    panel("economy.resources", {{"economy.population", &population_}, {"economy.peasants", &peasants_}, {"economy.scientists.count", &scientistCount_},
                                {"economy.soldiers.count", &soldierCount_}, {"economy.area", &area_}, {"economy.limit", &limit_},
                                {"economy.money", &money_}, {"economy.grain", &grain_}});
    panel("economy.increase", {{"economy.grain", &moreGrain_}, {"economy.population", &morePeople_}});
    panel("economy.expenses", {{"economy.science", &scienceCost_}, {"economy.army", &armyCost_}});
    panel("economy.balance", {{"economy.balance.text", &balance_}});
    right->SetMinSize(FromDIP(wxSize(300, -1)));
    all->Add(right, 0, wxEXPAND);
    SetSizer(all);
  }

  void refresh() override {
    const auto& c = own();
    // Sowing everything is nearly always right, so it is offered whenever the possible amount changes.
    const int before = sow_->max();
    sow_->setMost({sowable(c)});
    if (sow_->max() != before) sow_->set(sow_->max());
    sow_->setTitle(tr("economy.sow.title"));
    sowButton_->setMain(c.sown == 0 && sowable(c) > 0);
    trade_->setMost({c.grain, affordableGrain(c)});
    trade_->setTitle(tr("economy.trade", wxString::Format("%.2f", static_cast<double>(c.sciences[Financial].value)).utf8_string(),
                        wxString::Format("%.2f", 2 * static_cast<double>(c.sciences[Financial].value)).utf8_string()));
    scientists_->setMost({recruits(false), c.idleScientists});
    scientists_->setTitle(tr("economy.scientists", c.scientists));
    soldiers_->setMost({recruits(true), soldiersAtHome(state(), me())});
    soldiers_->setTitle(tr("economy.soldiers", c.soldiers));
    const auto people = [](int n) { return tr("unit.people", n); };
    const auto f = forecast(state(), me());
    population_->set(people(c.population()));
    peasants_->set(people(c.peasants));
    scientistCount_->set(people(c.scientists));
    soldierCount_->set(people(c.soldiers));
    area_->set(tr("unit.area", c.area));
    limit_->set(people(static_cast<int>(populationLimit(c))));
    money_->set(money(c.money), colour::good);
    grain_->set(tr("unit.grain", c.grain));
    moreGrain_->set("+" + tr("unit.grain", f.grain), colour::good);
    morePeople_->set("+" + people(f.people), f.people > 0 ? colour::good : colour::bad);
    scienceCost_->set(money(f.scientistWages), f.unpaidScientists ? colour::bad : colour::ink);
    armyCost_->set(money(f.soldierWages), f.unpaidSoldiers ? colour::bad : colour::ink);
    balance_->set(money(f.balance), f.balance < 0 ? colour::bad : colour::good);
    const auto warning = wageWarning(state(), me());
    warning_->setTitle(tr(warning.empty() ? "economy.outlook" : "economy.warning"), warning.empty() ? colour::ink : colour::bad);
    warningText_->set(warning.empty() ? tr(c.sown == 0 ? "economy.outlook.unsown" : "economy.outlook.good") : warning, !warning.empty() ? colour::bad : c.sown == 0 ? colour::money : colour::good);
  }

private:
  // How many peasants can be hired now.
  int recruits(bool soldiers) const {
    const auto& c = own();
    return std::max(0, std::min({c.peasants, c.money / kRecruitCost, soldiers ? kMaxSoldiers - c.soldiers : kMaxScientists - c.scientists}));
  }

  AmountCard *sow_, *trade_, *scientists_, *soldiers_;
  Button* sowButton_;
  Card* warning_;
  Label *warningText_, *population_, *peasants_, *scientistCount_, *soldierCount_, *area_, *limit_, *money_, *grain_, *moreGrain_, *morePeople_,
      *scienceCost_, *armyCost_, *balance_;
};

// --- Science ---

class ScienceTab : public TabPage {
public:
  ScienceTab(wxWindow* parent, GamePage& game) : TabPage(parent, game) {
    static const char* const kKeys[] = {"urban", "demographic", "agrarian", "financial", "military", "scientific"};
    // The hues of the original: blue, red, green, yellow, black and orange.
    static const wxColour kInks[] = {{20, 20, 255}, {255, 20, 20}, {0, 145, 0}, {245, 235, 0}, {50, 50, 50}, {255, 128, 0}};
    auto* all = new wxBoxSizer(wxVERTICAL);
    auto* grid = new wxGridSizer(2, FromDIP(kGap), FromDIP(kGap));
    for (int k = 0; k < kSciences; ++k) {
      auto& p = panels_[static_cast<std::size_t>(k)];
      const std::string key = std::string("science.") + kKeys[k];
      p.card = new Card(this, tr(key + ".title"));
      auto* row = new wxBoxSizer(wxHORIZONTAL);
      p.meter = new Meter(p.card, kInks[k]);
      p.meter->SetToolTip(w(tr("science.meter.tip")));
      row->Add(p.meter, 0, wxEXPAND | wxRIGHT, FromDIP(8));
      auto* column = new wxBoxSizer(wxVERTICAL);
      auto* first = new wxBoxSizer(wxHORIZONTAL);
      p.level = new Label(p.card, "", 1.0, true);
      p.discovery = new Label(p.card, "", 1.0, false, Label::Align::Right);
      first->Add(p.level, 1);
      first->Add(p.discovery, 1);
      column->Add(first, 0, wxEXPAND | wxBOTTOM, FromDIP(2));
      for (auto** label : {&p.value, &p.needed}) {
        *label = new Label(p.card, "");
        column->Add(*label, 0, wxEXPAND | wxBOTTOM, FromDIP(2));
      }
      column->AddStretchSpacer();
      auto* amount = new wxBoxSizer(wxHORIZONTAL);
      p.slider = new Slider(p.card, 0, 0, 0, [this, k] { assign(k, panels_[static_cast<std::size_t>(k)].slider->value()); });
      p.slider->SetToolTip(w(tr("science.slider.tip")));
      p.field = new NumberField(p.card, [this, k] { assign(k, panels_[static_cast<std::size_t>(k)].field->value(), true); });
      amount->Add(p.slider, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(4));
      amount->Add(p.field, 0, wxALIGN_CENTRE_VERTICAL);
      column->Add(amount, 0, wxEXPAND | wxBOTTOM, FromDIP(4));
      auto* buttons = new wxBoxSizer(wxHORIZONTAL);
      buttons->Add(new Button(p.card, tr("min"), Icon::None, [this, k] { assign(k, 0); }, Button::Look::Small), 0, wxRIGHT, FromDIP(4));
      p.year = new Button(p.card, tr("science.year"), Icon::None, [this, k] { assign(k, scientistsForDiscovery(own(), k)); }, Button::Look::Small);
      p.year->SetToolTip(w(tr("science.year.tip")));
      buttons->Add(p.year, 0, wxRIGHT, FromDIP(4));
      buttons->Add(new Button(p.card, tr("max"), Icon::None, [this, k] { assign(k, most(k)); }, Button::Look::Small), 0);
      column->Add(buttons, 0);
      row->Add(column, 1, wxEXPAND);
      p.card->body()->Add(row, 1, wxEXPAND);
      grid->Add(p.card, 1, wxEXPAND);
    }
    all->Add(grid, 1, wxEXPAND | wxBOTTOM, FromDIP(kGap));
    auto* bottom = new wxBoxSizer(wxHORIZONTAL);
    idle_ = new Label(this, "", 1.2, true);
    bottom->Add(idle_, 1, wxALIGN_CENTRE_VERTICAL);
    auto* none = new Button(this, tr("science.none"), Icon::Clear, [this] {
      for (int k = 0; k < kSciences; ++k) player().give({OrderType::SetScientists, {k, 0}});
      game_.refresh();
    });
    none->SetToolTip(w(tr("science.none.tip")));
    bottom->Add(none, 0);
    all->Add(bottom, 0, wxEXPAND);
    SetSizer(all);
  }

  void refresh() override {
    const auto& c = own();
    for (int k = 0; k < kSciences; ++k) {
      const auto& s = c.sciences[static_cast<std::size_t>(k)];
      auto& p = panels_[static_cast<std::size_t>(k)];
      const auto percent = [&](int work) { return s.needed > 0 ? static_cast<int>(std::min(100.0, 100.0 * work / s.needed)) : 0; };
      p.meter->set(percent(s.progress), percent(workAfterThisYear(c, k)));
      p.level->set(tr("science.level", s.level));
      p.value->set(tr("science.value." + std::to_string(k), u(wxString::Format("%.2f", static_cast<double>(s.value)))));
      const int missing = scientistsForDiscovery(c, k);
      p.needed->set(tr("science.needed", missing));
      const int years = yearsToDiscovery(c, k);
      if (s.scientists == 0 && years == 99) p.discovery->set(tr("science.never"), colour::quiet);
      else p.discovery->set(years == 99 ? tr("science.discovery.long") : tr("science.discovery", years), years == 1 ? colour::good : colour::ink);
      p.slider->setRange(0, most(k));
      p.slider->set(s.scientists);
      if (p.field->value() != s.scientists || p.field->GetValue().empty()) p.field->set(s.scientists);
      p.year->Enable(missing <= most(k));
    }
    idle_->set(tr("science.idle", c.idleScientists, c.scientists), c.idleScientists > 0 ? colour::bad : colour::ink);
  }

private:
  int most(int k) const { return own().idleScientists + own().sciences[static_cast<std::size_t>(k)].scientists; }
  void assign(int k, int n, bool typed = false) {
    n = std::min(n, most(k));
    player().give({OrderType::SetScientists, {k, n}});
    // An empty field stays empty while the player is typing.
    const bool empty = typed && panels_[static_cast<std::size_t>(k)].field->GetValue().empty();
    game_.refresh();
    if (empty) panels_[static_cast<std::size_t>(k)].field->ChangeValue("");
  }
  struct Panel {
    Card* card;
    Meter* meter;
    Label *level, *value, *needed, *discovery;
    Slider* slider;
    NumberField* field;
    Button* year;
  };
  std::array<Panel, kSciences> panels_{};
  Label* idle_;
};

}  // namespace

TabPage* makeInformationTab(wxWindow* parent, GamePage& game) { return new InformationTab(parent, game); }
TabPage* makeEconomyTab(wxWindow* parent, GamePage& game) { return new EconomyTab(parent, game); }
TabPage* makeScienceTab(wxWindow* parent, GamePage& game) { return new ScienceTab(parent, game); }

// --- Players ---

namespace {

class PlayersTab : public TabPage {
public:
  PlayersTab(wxWindow* parent, GamePage& game, Company*& company) : TabPage(parent, game) {
    auto* all = new wxBoxSizer(wxVERTICAL);
    company = company_ = new Company(this, game.frame());
    all->Add(company_, 1, wxEXPAND | wxBOTTOM, FromDIP(kGap));
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    const auto button = [&](const char* key, Icon icon, std::function<void()> action) {
      buttons_.push_back(new Button(this, tr(key), icon, std::move(action)));
      row->Add(buttons_.back(), 0, wxRIGHT, FromDIP(kGap));
    };
    button("room.remove", Icon::Exit, [this] {
      auto& client = *game_.frame().network;
      const int id = company_->selectedPlayer();
      const auto* p = client.player(id);
      if (p == nullptr || id == client.me) return tell(this, tr("room.remove.choose"));
      if (ask(this, tr("room.remove.ask", p->name) + "\n\n" + tr("room.remove.game"))) client.removePlayer(id);
    });
    button("room.set.minutes", Icon::Options, [this] {
      auto& client = *game_.frame().network;
      const long n = wxGetNumberFromUser(w(tr("room.set.minutes.text")), "", w(tr("title")), client.room.options.minutes, 0, net::kMostMinutes, this);
      if (n >= 0) client.setTurnLength(static_cast<int>(n));
    });
    button("room.end", Icon::Warning, [this] {
      if (ask(this, tr("room.end.ask"))) game_.frame().network->endGame();
    });
    all->Add(row, 0);
    SetSizer(all);
    company_->refreshChat();
  }

  void refresh() override {
    company_->refreshPlayers();
    for (auto* b : buttons_) b->Show(game_.frame().network->isHost());
    Layout();
  }

private:
  Company* company_;
  std::vector<Button*> buttons_;
};

}  // namespace

TabPage* makePlayersTab(wxWindow* parent, GamePage& game, Company*& company) { return new PlayersTab(parent, game, company); }

}  // namespace general::ui

#include <algorithm>
#include <memory>
#include <random>

#include "client/core/orders.h"
#include "client/core/texts.h"
#include "client/ui/pages.h"
#include "engine/game.h"

namespace general::ui {
namespace {

const char* const kCountries[] = {"russia", "germany", "france", "usa", "india", "australia", "england", "china", "pakistan", "iraq",
                                  "brazil", "argentina", "vietnam", "poland", "italy", "spain", "japan", "canada", "mexico", "turkey"};
constexpr int kRulers = 11;

std::uint32_t randomSeed() { return std::random_device{}(); }

}  // namespace

wxTextCtrl* textField(wxWindow* parent, const std::string& text) {
  auto* field = new wxTextCtrl(parent, wxID_ANY, w(text));
  field->SetBackgroundColour(colour::field);
  field->SetForegroundColour(colour::ink);
  return field;
}

std::string scriptTitle(const std::string& script) { return Texts::get().has("ai." + script) ? tr("ai." + script) : script; }

// --- Start ---

StartPage::StartPage(MainFrame& frame) : Page(&frame) {
  auto* menu = new wxBoxSizer(wxVERTICAL);
  menu->AddStretchSpacer(3);
  const auto entry = [&](const char* key, Icon icon, std::function<void()> action, bool enabled = true) {
    auto* button = new Button(this, tr(key), icon, std::move(action), Button::Look::Menu);
    button->Enable(enabled);
    menu->Add(button, 0, wxEXPAND | wxBOTTOM, FromDIP(6));
  };
  // Playing over a network comes with the server.
  entry("start.network", Icon::Globe, {}, false);
  if (frame.canContinue()) entry("start.continue", Icon::Next, [&frame] { frame.continueGame(); });
  entry("start.new", Icon::Flag, [&frame] { frame.showNewGame(); });
  entry("start.load", Icon::Folder, [&frame] { frame.loadGame(); });
  entry("start.hall", Icon::Table, [&frame] { frame.showHall(); });
  entry("start.options", Icon::Options, [&frame] { frame.showOptions(); });
  entry("start.help", Icon::Help, [&frame] { frame.showHelp(); });
  entry("start.authors", Icon::General, [&frame] { tell(&frame, tr("authors.text")); });
  entry("start.exit", Icon::Exit, [&frame] { frame.Close(); });
  menu->AddStretchSpacer(1);
  menu->SetMinSize(FromDIP(wxSize(250, -1)));
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  row->AddStretchSpacer();
  row->Add(menu, 0, wxEXPAND | wxRIGHT, FromDIP(48));
  SetSizer(row);
}

void StartPage::decorate(wxDC& dc) {
  // A placeholder until a picture is chosen: hills, a fortress and tents.
  const auto size = GetClientSize();
  const double W = size.x, H = size.y;
  const std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::CreateFromUnknownDC(dc));
  gc->SetPen(*wxTRANSPARENT_PEN);
  gc->SetBrush(wxColour(255, 240, 200, 150));
  gc->DrawEllipse(W * 0.44, H * 0.42, H * 0.16, H * 0.16);
  const auto hill = [&](double left, double top, double bend, const wxColour& ink) {
    auto path = gc->CreatePath();
    path.MoveToPoint(0, H);
    path.AddLineToPoint(0, H * left);
    path.AddCurveToPoint(W * 0.3, H * (top - bend), W * 0.6, H * (top + bend), W, H * top);
    path.AddLineToPoint(W, H);
    path.CloseSubpath();
    gc->SetBrush(ink);
    gc->FillPath(path);
  };
  hill(0.66, 0.62, 0.12, wxColour(136, 146, 150));
  // The fortress.
  const double s = H / 100, x = W * 0.20, y = H * 0.60;
  gc->SetBrush(wxColour(92, 96, 104));
  gc->DrawRectangle(x - 14 * s, y - 9 * s, 28 * s, 16 * s);
  for (const double tower : {-16.0, -3.5, 9.0}) {
    const double high = tower == -3.5 ? 19 : 14;
    gc->DrawRectangle(x + tower * s, y - high * s, 7 * s, (high + 7) * s);
    for (int i = 0; i < 3; ++i) gc->DrawRectangle(x + (tower + i * 2.6) * s, y - (high + 1.6) * s, 1.8 * s, 1.8 * s);
  }
  gc->SetPen(gc->CreatePen(wxGraphicsPenInfo(wxColour(70, 60, 50), 0.4 * s)));
  gc->StrokeLine(x, y - 20 * s, x, y - 29 * s);
  gc->SetPen(*wxTRANSPARENT_PEN);
  gc->SetBrush(wxColour(180, 40, 36));
  gc->DrawRectangle(x, y - 29 * s, 7 * s, 4 * s);
  hill(0.74, 0.76, 0.05, wxColour(112, 128, 92));
  for (int i = 0; i < 5; ++i) {
    const double tx = W * (0.08 + 0.11 * i), ty = H * (0.86 + 0.02 * (i % 2)), t = (7 + i % 3) * s;
    wxPoint2DDouble tent[] = {{tx - t, ty}, {tx, ty - t * 1.3}, {tx + t, ty}};
    gc->SetBrush(i % 2 == 0 ? wxColour(226, 214, 184) : wxColour(204, 188, 150));
    gc->DrawLines(3, tent);
    wxPoint2DDouble door[] = {{tx - t * 0.2, ty}, {tx, ty - t * 0.7}, {tx + t * 0.2, ty}};
    gc->SetBrush(wxColour(90, 70, 50));
    gc->DrawLines(3, door);
  }
  hill(0.93, 0.95, 0.03, wxColour(78, 94, 62));
  gc->Flush();
  dc.SetFont(font(this, 4.2, true));
  const auto title = w(tr("title"));
  const int at = FromDIP(44);
  dc.SetTextForeground(wxColour(60, 60, 70));
  dc.DrawText(title, at + FromDIP(2), at + FromDIP(2));
  dc.SetTextForeground(*wxWHITE);
  dc.DrawText(title, at, at);
  dc.SetFont(font(this, 1.0));
  dc.SetTextForeground(*wxWHITE);
  dc.DrawText(w(tr("version", GENERAL_VERSION)), FromDIP(12), size.y - dc.GetCharHeight() - FromDIP(8));
}

// --- New game ---

NewGamePage::NewGamePage(MainFrame& frame) : Page(&frame), frame_(frame) {
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  auto* left = new wxBoxSizer(wxVERTICAL);

  auto* level = new Card(this, tr("new.level"));
  const int difficulty = std::clamp(frame.settings.number("difficulty", 1), 0, 2);
  static const char* const kLevels[] = {"level.training", "level.normal", "level.expert"};
  for (int i = 0; i < 3; ++i) {
    levels_[i] = new Toggle(level, tr(kLevels[i]), i == difficulty, true, [this, i] {
      for (int k = 0; k < 3; ++k) levels_[k]->set(k == i);
      changed();
    });
    level->body()->Add(levels_[i], 0, wxEXPAND | wxBOTTOM, FromDIP(3));
  }
  levelText_ = new Label(level, "", 0.95);
  levelText_->wrap();
  level->body()->Add(levelText_, 1, wxEXPAND | wxTOP, FromDIP(4));
  level->SetMinSize(FromDIP(wxSize(320, 205)));
  left->Add(level, 0, wxEXPAND | wxBOTTOM, FromDIP(kGap));

  auto* world = new Card(this, tr("new.world"));
  const auto slider = [&](Label*& label, Slider*& control, int low, int high, int value) {
    label = new Label(world, "", 1.0, true);
    control = new Slider(world, low, high, value, [this] { changed(); });
    world->body()->Add(label, 0, wxEXPAND);
    world->body()->Add(control, 0, wxEXPAND | wxBOTTOM, FromDIP(6));
  };
  slider(widthText_, width_, kMinWidth, kMaxWidth, frame.settings.number("map_width", 100));
  slider(countriesText_, countries_, 2, kMaxCountries, frame.settings.number("countries", 10));
  slider(humansText_, humans_, 1, kMaxCountries, frame.settings.number("humans", 1));
  difficulty_ = new Label(world, "", 1.1, true);
  world->body()->Add(difficulty_, 0, wxEXPAND | wxTOP, FromDIP(4));
  left->Add(world, 0, wxEXPAND | wxBOTTOM, FromDIP(kGap));

  auto* advice = new Card(this, tr("new.advice.title"));
  auto* text = new Label(advice, tr("new.advice"));
  text->wrap();
  advice->body()->Add(text, 1, wxEXPAND);
  left->Add(advice, 1, wxEXPAND);

  auto* right = new wxBoxSizer(wxVERTICAL);
  map_ = new MapView(this);
  right->Add(map_, 1, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(new Button(this, tr("new.generate"), Icon::Map, [this] { generate(); }), 0, wxRIGHT, FromDIP(kGap));
  auto* go = new Button(this, tr("new.choose"), Icon::Flag, [this] {
    if (seed_ == 0) generate();
    auto& s = frame_.settings;
    for (int i = 0; i < 3; ++i)
      if (levels_[i]->on()) s.set("difficulty", i);
    s.set("map_width", width_->value());
    s.set("countries", countries_->value());
    s.set("humans", humans_->value());
    frame_.showCountryChoice(setup());
  });
  buttons->Add(go, 0);
  buttons->AddStretchSpacer();
  buttons->Add(new Button(this, tr("help"), Icon::Help, [this] { frame_.showHelp("start"); }), 0, wxRIGHT, FromDIP(kGap));
  buttons->Add(new Button(this, tr("back"), Icon::Back, [this] { frame_.showStart(); }), 0);
  right->Add(buttons, 0, wxEXPAND);

  row->Add(left, 0, wxEXPAND | wxALL, FromDIP(12));
  row->Add(right, 1, wxEXPAND | wxTOP | wxRIGHT | wxBOTTOM, FromDIP(12));
  SetSizer(row);
  changed();
  generate();
}

GameSetup NewGamePage::setup() const {
  GameSetup g;
  g.width = width_->value();
  g.difficulty = levels_[0]->on() ? Difficulty::Training : levels_[2]->on() ? Difficulty::Expert : Difficulty::Normal;
  g.rules = frame_.rules();
  g.seed = seed_;
  for (int i = 0; i < countries_->value(); ++i)
    g.players.push_back({std::string("#") + kCountries[i], i < humans_->value() ? Controller::Human : Controller::Computer, frame_.computerScript()});
  return g;
}

void NewGamePage::changed() {
  const bool expert = levels_[2]->on();
  levelText_->set(tr(levels_[0]->on() ? "level.training.text" : expert ? "level.expert.text" : "level.normal.text"));
  if (expert) width_->set(kMaxWidth);
  width_->Enable(!expert);
  humans_->setRange(1, countries_->value());
  widthText_->set(tr("new.width", width_->value(), width_->value() * width_->value()));
  countriesText_->set(tr("new.countries", countries_->value()));
  humansText_->set(tr("new.humans", humans_->value()));
  difficulty_->set(tr("new.difficulty", difficultyPercent(width_->value(), countries_->value())), colour::accent);
  // The map no longer fits these choices.
  if (seed_ != 0 && (map_->mapWidth() != width_->value() || map_->countries() != countries_->value())) {
    seed_ = 0;
    map_->clear();
  }
}

void NewGamePage::generate() {
  const wxBusyCursor busy;
  do seed_ = randomSeed();
  while (seed_ == 0);
  const auto state = newGame(setup());
  map_->show(state, std::vector<bool>(kMaxCountries + 1, true));
}

// --- Choice of countries ---

CountryPage::CountryPage(MainFrame& frame, const GameSetup& setup) : Page(&frame), frame_(frame), setup_(setup), preview_(newGame(setup)) {
  humans_ = static_cast<std::size_t>(std::count_if(setup_.players.begin(), setup_.players.end(), [](const auto& p) { return p.controller == Controller::Human; }));
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  map_ = new MapView(this);
  map_->show(preview_, std::vector<bool>(kMaxCountries + 1, true));
  map_->onClick = [this](int c) { choose(c); };
  row->Add(map_, 1, wxEXPAND | wxALL, FromDIP(12));

  auto* side = new wxBoxSizer(wxVERTICAL);
  title_ = new Label(this, "", 1.3, true);
  side->Add(title_, 0, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  auto* card = new Card(this, tr("choose.country"));
  countryName_ = new Label(card, "", 1.5, true);
  card->body()->Add(countryName_, 0, wxEXPAND | wxBOTTOM, FromDIP(4));
  details_ = new Label(card, "");
  details_->wrap();
  details_->SetMinSize(FromDIP(wxSize(-1, 70)));
  card->body()->Add(details_, 0, wxEXPAND);
  side->Add(card, 0, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  auto* player = new Card(this, tr("choose.name"));
  name_ = textField(player, "");
  name_->SetMaxLength(40);
  player->body()->Add(name_, 0, wxEXPAND);
  side->Add(player, 0, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  confirm_ = new Button(this, tr("choose.confirm"), Icon::Next, [this] { confirm(); });
  side->Add(confirm_, 0, wxEXPAND);
  side->AddStretchSpacer();
  side->Add(new Button(this, tr("choose.other.map"), Icon::Back, [this] { frame_.showNewGame(); }), 0, wxEXPAND);
  side->SetMinSize(FromDIP(wxSize(290, -1)));
  row->Add(side, 0, wxEXPAND | wxTOP | wxRIGHT | wxBOTTOM, FromDIP(12));
  SetSizer(row);
  nextPlayer();
}

void CountryPage::nextPlayer() {
  title_->set(humans_ == 1 ? tr("choose.title") : tr("choose.player", static_cast<int>(chosen_.size()) + 1));
  const auto last = frame_.settings.text("player." + std::to_string(chosen_.size() + 1), "");
  name_->SetValue(w(last.empty() ? tr("ruler." + std::to_string(randomSeed() % kRulers + 1)) : last));
  country_ = 0;
  map_->highlight(0);
  countryName_->set("–");
  details_->set(tr("choose.click"));
  confirm_->Enable(false);
}

void CountryPage::choose(int country) {
  if (std::find(chosen_.begin(), chosen_.end(), country) != chosen_.end()) return tell(this, tr("choose.occupied"));
  country_ = country;
  map_->highlight(country);
  const auto& c = preview_.country(country);
  countryName_->set(countryName(preview_, country), colour::accent);
  std::string neighbours;
  for (int k = 1; k <= preview_.countryCount; ++k)
    if (preview_.relation(country, k).neighbour) neighbours += (neighbours.empty() ? "" : ", ") + countryName(preview_, k);
  details_->set(tr("choose.details", c.area, neighbours));
  confirm_->Enable();
}

void CountryPage::confirm() {
  if (country_ == 0) return;
  auto name = u(name_->GetValue().Trim().Trim(false));
  if (name.empty() || name.size() > kLongestName) return tell(this, tr("choose.name.wrong"));
  frame_.settings.set("player." + std::to_string(chosen_.size() + 1), name);
  auto& player = setup_.players[static_cast<std::size_t>(country_ - 1)];
  chosen_.push_back(country_);
  player.ruler = name;
  if (chosen_.size() < humans_) return nextPlayer();
  bool close = false;
  for (int a : chosen_)
    for (int b : chosen_) close |= preview_.relation(a, b).neighbour;
  if (close && !ask(this, tr("choose.neighbours"))) return frame_.showNewGame();
  for (std::size_t i = 0; i < setup_.players.size(); ++i)
    setup_.players[i].controller = std::find(chosen_.begin(), chosen_.end(), static_cast<int>(i) + 1) != chosen_.end() ? Controller::Human : Controller::Computer;
  frame_.startGame(newGame(setup_));
}

// --- Between two players ---

ReadyPage::ReadyPage(MainFrame& frame) : Page(&frame) {
  const auto& s = frame.session->state;
  const int c = frame.session->current;
  auto* all = new wxBoxSizer(wxVERTICAL);
  all->AddStretchSpacer();
  auto* card = new Card(this);
  const auto line = [&](const std::string& text, double size, const wxColour& ink) {
    auto* label = new Label(card, text, size, size > 1, Label::Align::Centre);
    label->set(text, ink);
    card->body()->Add(label, 0, wxEXPAND | wxALL, FromDIP(8));
  };
  line(tr("ready.title"), 1.2, colour::quiet);
  line(s.country(c).ruler, 2.4, colour::navy);
  line(countryName(s, c) + ", " + tr("year", s.year), 1.4, colour::ink);
  if (frame.session->humansLeft() > 1) line(tr("ready.others"), 1.0, colour::quiet);
  auto* go = new Button(card, tr("ready.go"), Icon::Next, [&frame] { frame.showGame(); });
  card->body()->Add(go, 0, wxALIGN_CENTRE | wxALL, FromDIP(12));
  card->SetMinSize(FromDIP(wxSize(460, -1)));
  all->Add(card, 0, wxALIGN_CENTRE);
  all->AddStretchSpacer();
  SetSizer(all);
  go->SetFocus();
}

}  // namespace general::ui

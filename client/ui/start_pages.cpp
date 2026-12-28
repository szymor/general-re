#include <wx/image.h>

#include <algorithm>
#include <map>
#include <random>
#include <string>

#include "client/core/orders.h"
#include "client/core/texts.h"
#include "client/ui/pages.h"
#include "commit.h"
#include "engine/game.h"

namespace general::ui {
namespace {

constexpr int kRulers = 11;
constexpr double kTitleCentre = 0.53;  // what is in the middle of the page, across the picture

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
  const auto entry = [&](const char* key, Icon icon, std::function<void()> action) {
    auto* button = new Button(this, tr(key), icon, std::move(action), Button::Look::Menu);
    menu->Add(button, 0, wxEXPAND | wxBOTTOM, FromDIP(6));
  };
  // The first entry has the focus, so that Enter goes on with the last game.
  if (frame.canContinue()) entry("start.continue", Icon::Next, [&frame] { frame.continueGame(); });
  entry("start.new", Icon::New, [&frame] { frame.showNewGame(); });
  entry("start.load", Icon::Folder, [&frame] { frame.loadGame(); });
  entry("start.network", Icon::Globe, [&frame] { frame.showConnect(); });
  entry("start.hall", Icon::Table, [&frame] { frame.showHall(); });
  entry("start.options", Icon::Options, [&frame] { frame.showOptions(); });
  entry("start.help", Icon::Help, [&frame] { frame.showHelp(); });
  entry("start.authors", Icon::People, [&frame] { tell(&frame, tr("authors.text")); });
  entry("start.exit", Icon::Exit, [&frame] { frame.Close(); });
  menu->AddStretchSpacer(1);
  menu->SetMinSize(FromDIP(wxSize(250, -1)));
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  row->AddStretchSpacer();
  row->Add(menu, 0, wxEXPAND | wxRIGHT, FromDIP(48));
  SetSizer(row);
}

namespace {

// The game's name in the current language, drawn by tools/titles.sh; larger in a larger window.
wxBitmap titleLetters(wxWindow* window, double scale) {
  auto image = embeddedPicture(tr("title.picture"));
  if (!image.IsOk()) return {};
  const int height = std::clamp(wxRound(window->GetClientSize().y * 0.17), window->FromDIP(100), window->FromDIP(190));
  const double zoom = height * scale / image.GetHeight();
  image.Rescale(std::max(1, wxRound(image.GetWidth() * zoom)), std::max(1, wxRound(image.GetHeight() * zoom)), wxIMAGE_QUALITY_HIGH);
  return wxBitmap(image, wxBITMAP_SCREEN_DEPTH, scale);
}

// The part of a picture that fills the page without distortion; centre is what stays in the middle, across the picture.
wxImage fillPage(const wxImage& whole, const wxSize& size, double scale, double centre, double down = 0.5) {
  const int width = std::max(1, wxRound(size.x * scale)), height = std::max(1, wxRound(size.y * scale));
  if (!whole.IsOk()) return {};
  const double zoom = std::max(static_cast<double>(width) / whole.GetWidth(), static_cast<double>(height) / whole.GetHeight());
  const int w = std::min(whole.GetWidth(), wxRound(width / zoom)), h = std::min(whole.GetHeight(), wxRound(height / zoom));
  const int x = std::clamp(wxRound(whole.GetWidth() * centre - w / 2.0), 0, whole.GetWidth() - w);
  auto image = whole.GetSubImage(wxRect(x, wxRound((whole.GetHeight() - h) * down), w, h));
  image.Rescale(width, height, wxIMAGE_QUALITY_HIGH);
  return image;
}

wxBitmap titlePicture(const wxSize& size, double scale) {
  static const wxImage whole = embeddedPicture("title");
  // Grand Duke Vytautas, in red, stays visible left of the menu.
  auto image = fillPage(whole, size, scale, kTitleCentre);
  if (!image.IsOk()) return {};
  const int width = image.GetWidth(), height = image.GetHeight();
  // Darker behind the title at the top and the version at the bottom.
  auto* p = image.GetData();
  for (int y = 0; y < height; ++y) {
    const double at = static_cast<double>(y) / height;
    const double light = std::min({1.0, 0.45 + at * 2.2, 0.55 + (1 - at) * 7});
    for (int i = 0; i < 3 * width; ++i, ++p) *p = static_cast<unsigned char>(*p * light);
  }
  return wxBitmap(image, wxBITMAP_SCREEN_DEPTH, scale);
}

// A line of text in the middle of a card.
Label* centred(Card* card, const std::string& text, double size, const wxColour& ink) {
  auto* label = new Label(card, text, size, size > 1, Label::Align::Centre);
  label->set(text, ink);
  card->body()->Add(label, 0, wxEXPAND | wxALL, card->FromDIP(kGap));
  return label;
}

}  // namespace

bool PagePicture::draw(wxDC& dc, const wxWindow& page, const wxPoint& offset) {
  const auto size = page.GetClientSize();
  if (size.x <= 0 || size.y <= 0) return true;
  if (size_ != size) {
    const double scale = page.GetContentScaleFactor();
    const auto image = fillPage(embeddedPicture(name_), size, scale, 0.5, down_);
    bitmap_ = image.IsOk() ? wxBitmap(image, wxBITMAP_SCREEN_DEPTH, scale) : wxBitmap();
    size_ = size;
  }
  if (bitmap_.IsOk()) dc.DrawBitmap(bitmap_, -offset.x, -offset.y);
  return bitmap_.IsOk();
}

void StartPage::decorate(wxDC& dc) {
  const auto size = GetClientSize();
  if (size.x <= 0 || size.y <= 0) return;
  if (pictureSize_ != size) {
    picture_ = titlePicture(size, GetContentScaleFactor());
    title_ = titleLetters(this, GetContentScaleFactor());
    pictureSize_ = size;
  }
  if (picture_.IsOk()) dc.DrawBitmap(picture_, 0, 0);
  if (title_.IsOk()) dc.DrawBitmap(title_, FromDIP(32), FromDIP(20), true);
  dc.SetFont(font(this, 1.0));
  dc.SetTextForeground(*wxWHITE);
  dc.DrawText(GENERAL_COMMIT, FromDIP(12), size.y - dc.GetCharHeight() - FromDIP(8));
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
  level->SetMinSize(FromDIP(wxSize(340, 215)));
  left->Add(level, 0, wxEXPAND | wxBOTTOM, FromDIP(kGap));

  auto* world = new Card(this, tr("new.world"));
  const auto slider = [&](Label*& label, Slider*& control, int low, int high, int value) {
    label = new Label(world, "", 1.0, true);
    control = new Slider(world, low, high, value, [this] { changed(); });
    world->body()->Add(label, 0, wxEXPAND);
    world->body()->Add(control, 0, wxEXPAND | wxBOTTOM, FromDIP(6));
  };
  auto* shape = new wxBoxSizer(wxHORIZONTAL);
  const bool round = frame.settings.flag("round_world", true);
  round_ = new Toggle(world, tr("new.round"), round, true, [this] { square_->set(false); changed(); generate(); });
  square_ = new Toggle(world, tr("new.square"), !round, true, [this] { round_->set(false); changed(); generate(); });
  round_->SetToolTip(w(tr("new.round.tip")));
  square_->SetToolTip(w(tr("new.square.tip")));
  shape->Add(round_, 0, wxRIGHT, FromDIP(12));
  shape->Add(square_, 0);
  world->body()->Add(shape, 0, wxEXPAND | wxBOTTOM, FromDIP(4));
  slider(widthText_, width_, kMinWidth, kMaxWidth, frame.settings.number("map_width", 100));
  slider(countriesText_, countries_, 2, kMaxCountries, frame.settings.number("countries", 10));
  slider(humansText_, humans_, 1, kMaxCountries, frame.settings.number("humans", 1));
  difficulty_ = new Label(world, "", 1.1, true);
  world->body()->Add(difficulty_, 0, wxEXPAND | wxTOP, FromDIP(4));
  left->Add(world, 0, wxEXPAND | wxBOTTOM, FromDIP(kGap));

  auto* rules = new Card(this, tr("new.rules"));
  rules->body()->Add(new Label(rules, tr("option.ai"), 1.0, true), 0, wxEXPAND);
  wxArrayString titles;
  std::vector<std::string> scripts;
  int chosen = 0;
  for (const auto& name : frame.library.players()) {
    if (name == frame.computerScript()) chosen = static_cast<int>(scripts.size());
    scripts.push_back(name);
    titles.push_back(w(scriptTitle(name)));
  }
  auto* players = new wxChoice(rules, wxID_ANY, wxDefaultPosition, wxDefaultSize, titles);
  players->SetSelection(chosen);
  players->Bind(wxEVT_CHOICE, [this, scripts](wxCommandEvent& e) { frame_.settings.set("ai", scripts[static_cast<std::size_t>(e.GetSelection())]); });
  rules->body()->Add(players, 0, wxEXPAND | wxTOP | wxBOTTOM, FromDIP(4));
  const auto rule = [&](const std::string& key, bool standard) {
    auto* box = new Toggle(rules, tr("rule." + key), frame.settings.flag(key, standard));
    box->onChange([this, box, key] { frame_.settings.set(key, box->on()); });
    box->SetToolTip(w(tr("option." + key + ".text")));
    rules->body()->Add(box, 0, wxEXPAND);
  };
  rule("die_after_move", true);
  rule("population_to_winner", false);
  left->Add(rules, 1, wxEXPAND);

  auto* right = new wxBoxSizer(wxVERTICAL);
  map_ = new MapView(this);
  right->Add(map_, 1, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(new Button(this, tr("new.generate"), Icon::Landscape, [this] { generate(); }, Button::Look::Tall), 0, wxRIGHT, FromDIP(kGap));
  auto* go = new Button(this, tr("new.choose"), Icon::Territory, [this] {
    if (seed_ == 0) generate();
    auto& s = frame_.settings;
    for (int i = 0; i < 3; ++i)
      if (levels_[i]->on()) s.set("difficulty", i);
    s.set("round_world", round_->on());
    s.set("map_width", width_->value());
    s.set("countries", countries_->value());
    s.set("humans", humans_->value());
    frame_.showCountryChoice(setup());
  }, Button::Look::Tall);
  buttons->Add(go, 0);
  buttons->AddStretchSpacer();
  buttons->Add(new Button(this, tr("help"), Icon::Question, [this] { frame_.showHelp("start"); }, Button::Look::Tall), 0, wxRIGHT, FromDIP(kGap));
  buttons->Add(new Button(this, tr("back"), Icon::Door, [this] { frame_.showStart(); }, Button::Look::Tall), 0);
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
  g.round = round_->on();
  g.difficulty = levels_[0]->on() ? Difficulty::Training : levels_[2]->on() ? Difficulty::Expert : Difficulty::Normal;
  g.rules = frame_.rules();
  g.seed = seed_;
  for (int i = 0; i < countries_->value(); ++i)
    g.players.push_back({std::string("#") + kCountryNames[i], i < humans_->value() ? Controller::Human : Controller::Computer, frame_.computerScript()});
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
  confirm_ = new Button(this, tr("choose.confirm"), Icon::Flag, [this] { confirm(); });
  side->Add(confirm_, 0, wxEXPAND);
  side->AddStretchSpacer();
  side->Add(new Button(this, tr("choose.other.map"), Icon::Bin, [this] { frame_.showNewGame(); }), 0, wxEXPAND);
  side->SetMinSize(FromDIP(wxSize(290, -1)));
  row->Add(side, 0, wxEXPAND | wxTOP | wxRIGHT | wxBOTTOM, FromDIP(12));
  choice_ = row;

  ready_ = new wxBoxSizer(wxVERTICAL);
  ready_->AddStretchSpacer();
  auto* call = new Card(this);
  number_ = centred(call, "", 2.0, colour::navy);
  centred(call, tr("choose.get.ready"), 1.2, colour::ink);
  centred(call, tr("ready.others"), 1.0, colour::quiet);
  go_ = new Button(call, tr("ready.go"), Icon::Next, [this] { getReady(false); });
  call->body()->Add(go_, 0, wxALIGN_CENTRE | wxALL, FromDIP(kGap));
  call->SetMinSize(FromDIP(wxSize(420, -1)));
  ready_->Add(call, 0, wxALIGN_CENTRE | wxBOTTOM, FromDIP(24));

  auto* all = new wxBoxSizer(wxVERTICAL);
  all->Add(choice_, 1, wxEXPAND);
  all->Add(ready_, 1, wxEXPAND);
  SetSizer(all);
  nextPlayer();
}

void CountryPage::background(wxDC& dc, const wxPoint& offset, const wxSize& size) {
  if (!gettingReady_ || !cards_.draw(dc, *this, offset)) Page::background(dc, offset, size);
}

void CountryPage::getReady(bool on) {
  gettingReady_ = on;
  GetSizer()->Show(choice_, !on, true);
  GetSizer()->Show(ready_, on, true);
  Layout();
  Refresh();
  if (on) go_->SetFocus();
  else name_->SetFocus();
}

void CountryPage::nextPlayer() {
  title_->set(humans_ == 1 ? tr("choose.title") : tr("choose.player", static_cast<int>(chosen_.size()) + 1));
  // A random name that no other player of this game has taken, if any is left.
  std::vector<std::string> names;
  for (int i = 1; i <= kRulers; ++i) {
    auto name = tr("ruler." + std::to_string(i));
    if (std::none_of(chosen_.begin(), chosen_.end(), [&](int c) { return setup_.players[static_cast<std::size_t>(c - 1)].ruler == name; }))
      names.push_back(std::move(name));
  }
  name_->SetValue(w(names.empty() ? tr("ruler.1") : names[randomSeed() % names.size()]));
  country_ = 0;
  map_->highlight(0);
  countryName_->set("–");
  details_->set(tr("choose.click"));
  confirm_->Enable(false);
  number_->set(tr("choose.number", static_cast<int>(chosen_.size()) + 1), colour::navy);
  getReady(humans_ > 1);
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

void ReadyPage::background(wxDC& dc, const wxPoint& offset, const wxSize& size) {
  if (!map_.draw(dc, *this, offset)) Page::background(dc, offset, size);
}

ReadyPage::ReadyPage(MainFrame& frame) : Page(&frame) {
  const auto& s = frame.session->state;
  const int c = frame.session->current;
  auto* all = new wxBoxSizer(wxVERTICAL);
  all->AddStretchSpacer();
  auto* card = new Card(this);
  centred(card, tr("ready.title"), 1.2, colour::quiet);
  centred(card, s.country(c).ruler, 2.4, colour::navy);
  centred(card, countryName(s, c) + ", " + tr("year", s.year), 1.4, colour::ink);
  if (frame.session->humansLeft() > 1) centred(card, tr("ready.others"), 1.0, colour::quiet);
  auto* go = new Button(card, tr("ready.go"), Icon::Next, [&frame] { frame.showGame(); });
  card->body()->Add(go, 0, wxALIGN_CENTRE | wxALL, FromDIP(12));
  card->SetMinSize(FromDIP(wxSize(460, -1)));
  all->Add(card, 0, wxALIGN_CENTRE);
  all->AddStretchSpacer();
  SetSizer(all);
  go->SetFocus();
}

}  // namespace general::ui

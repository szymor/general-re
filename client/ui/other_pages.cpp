#include <wx/filedlg.h>
#include <wx/filename.h>

#include <algorithm>
#include <numeric>

#include "client/core/files.h"
#include "client/core/orders.h"
#include "client/core/texts.h"
#include "client/ui/pages.h"
#include "engine/game.h"

namespace general::ui {
namespace {

constexpr int kParameters = 12;

double figure(const YearRecord& r, int parameter) {
  switch (parameter) {
    case 0: return r.area;
    case 1: return r.peasants + r.soldiers + r.scientists;
    case 2: return r.peasants;
    case 3: return r.soldiers;
    case 4: return r.scientists;
    case 5: return r.harvest;
    default: return r.levels[static_cast<std::size_t>(parameter - 6)];
  }
}

std::string levelName(Difficulty d) { return tr(d == Difficulty::Training ? "level.training" : d == Difficulty::Expert ? "level.expert" : "level.normal"); }

// Dialogs look like the game's pages.
Page* fillDialog(wxDialog* dialog, const wxSize& size) {
  dialog->SetBackgroundStyle(wxBG_STYLE_PAINT);
  auto* page = new Page(dialog);
  auto* sizer = new wxBoxSizer(wxVERTICAL);
  sizer->Add(page, 1, wxEXPAND);
  dialog->SetSizer(sizer);
  auto* parent = dialog->GetParent();
  const auto room = parent->GetClientSize();
  dialog->SetMinClientSize(dialog->FromDIP(wxSize(560, 380)));
  dialog->SetClientSize(std::min(dialog->FromDIP(size.x), room.x), std::min(dialog->FromDIP(size.y), room.y));
  dialog->CentreOnParent();
  dialog->Bind(wxEVT_CHAR_HOOK, [dialog](wxKeyEvent& e) {
    if (e.GetKeyCode() == WXK_ESCAPE) dialog->EndModal(wxID_CANCEL);
    else e.Skip();
  });
  return page;
}

}  // namespace

// --- Hall of Fame ---

HallPage::HallPage(MainFrame& frame, int place) : Page(&frame) {
  auto* all = new wxBoxSizer(wxVERTICAL);
  auto* card = new Card(this, tr("hall.title"));
  auto* table = new Table(card, {{"", 1, true}, {tr("hall.name"), 6}, {tr("hall.score"), 3, true}, {tr("hall.countries"), 3, true}, {tr("hall.destroyed"), 3, true},
                                 {tr("hall.year"), 2, true}, {tr("hall.levels"), 3, true}, {tr("hall.saves"), 3, true}, {tr("hall.level"), 4}});
  table->keepSelection(false);
  std::vector<std::vector<TableCell>> rows;
  for (std::size_t i = 0; i < frame.hall.records().size(); ++i) {
    const auto& r = frame.hall.records()[i];
    std::vector<TableCell> row{{std::to_string(i + 1)}, {r.name}, {std::to_string(r.score)}, {std::to_string(r.countries)}, {std::to_string(r.destroyed)},
                               {std::to_string(r.year)}, {std::to_string(r.levels)}, {std::to_string(r.saves)}, {levelName(r.difficulty)}};
    if (static_cast<int>(i) == place)
      for (auto& cell : row) cell.bold = true, cell.ink = colour::good;
    rows.push_back(std::move(row));
  }
  if (rows.empty()) rows.push_back({{}, {tr("hall.empty"), colour::quiet}});
  table->setRows(std::move(rows));
  card->body()->Add(table, 1, wxEXPAND);
  all->Add(card, 1, wxEXPAND | wxALL, FromDIP(12));
  auto* formula = new Card(this, tr("hall.formula.title"));
  auto* text = new Label(formula, tr("hall.formula"));
  text->wrap();
  text->SetMinSize(FromDIP(wxSize(-1, 80)));
  formula->body()->Add(text, 0, wxEXPAND);
  all->Add(formula, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(new Button(this, tr("back"), Icon::Back, [&frame] { frame.session ? frame.showGameOver() : frame.showStart(); }), 0);
  buttons->AddStretchSpacer();
  auto* clear = new Button(this, tr("hall.clear"), Icon::Exit, [&frame] {
    if (!ask(&frame, tr("ask.hall.clear"))) return;
    frame.hall.clear();
    frame.showHall();
  });
  clear->Enable(!frame.hall.records().empty());
  buttons->Add(clear, 0);
  all->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
  SetSizer(all);
}

// --- Options ---

namespace {

// During a game only what can be changed at any time without surprise.
void addOptions(Card* card, MainFrame& frame, bool all, std::function<void()> languageChosen) {
  auto& settings = frame.settings;
  const auto toggle = [&](const char* key, bool standard) {
    auto* box = new Toggle(card, tr(std::string("option.") + key), settings.flag(key, standard));
    box->onChange([&frame, box, key] { frame.settings.set(key, box->on()); });
    card->body()->Add(box, 0, wxEXPAND | wxBOTTOM, card->FromDIP(2));
  };
  const auto note = [&](const std::string& text) {
    auto* label = new Label(card, "", 0.95);
    label->set(text, colour::quiet);
    label->wrap();
    label->SetMinSize(card->FromDIP(wxSize(-1, 40)));
    card->body()->Add(label, 0, wxEXPAND | wxLEFT | wxBOTTOM, card->FromDIP(8));
  };

  auto* row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(new Label(card, tr("option.language"), 1.0, true), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, card->FromDIP(8));
  wxArrayString languages;
  int current = 0;
  for (const auto& code : Texts::languages()) {
    if (code == Texts::get().language()) current = static_cast<int>(languages.size());
    languages.push_back(w(Texts::all(code).at("language")));
  }
  auto* choice = new wxChoice(card, wxID_ANY, wxDefaultPosition, wxDefaultSize, languages);
  choice->SetSelection(current);
  choice->Bind(wxEVT_CHOICE, [&frame, languageChosen](wxCommandEvent& e) {
    frame.settings.set("language", Texts::languages()[static_cast<std::size_t>(e.GetSelection())]);
    if (languageChosen) languageChosen();
  });
  row->Add(choice, 0, wxALIGN_CENTRE_VERTICAL);
  card->body()->Add(row, 0, wxEXPAND | wxBOTTOM, card->FromDIP(6));
  toggle("hints", true);
  if (all) {
    toggle("remember_tab", false);
    toggle("skip_ready", true);
    toggle("save_on_exit", false);
  }
  if (Music::available()) {
    auto* music = new wxBoxSizer(wxHORIZONTAL);
    auto* on = new Toggle(card, tr("option.music"), settings.flag("music", true));
    music->Add(on, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, card->FromDIP(16));
    music->Add(new Label(card, tr("option.volume")), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, card->FromDIP(8));
    auto* volume = new Slider(card, 0, 100, std::clamp(settings.number("music_volume", 50), 0, 100), {});
    volume->SetMinSize(card->FromDIP(wxSize(200, 30)));
    volume->Enable(on->on());
    music->Add(volume, 0, wxALIGN_CENTRE_VERTICAL);
    on->onChange([&frame, on, volume] {
      frame.settings.set("music", on->on());
      volume->Enable(on->on());
      frame.applyMusic();
    });
    volume->onChange([&frame, volume] {
      frame.settings.set("music_volume", volume->value());
      frame.applyMusic();
    });
    card->body()->Add(music, 0, wxEXPAND | wxTOP | wxBOTTOM, card->FromDIP(4));
    if (all) note(tr("option.music.text", MainFrame::dataPath("music")));
  }
  if (all) {
    card->body()->Add(new Label(card, tr("option.ai"), 1.0, true), 0, wxEXPAND | wxBOTTOM, card->FromDIP(4));
    note(tr("option.ai.text", MainFrame::dataPath("scripts")));
  }
}

}  // namespace

OptionsPage::OptionsPage(MainFrame& frame, std::function<void()> back) : Page(&frame), frame_(frame) {
  auto* all = new wxBoxSizer(wxVERTICAL);
  auto* card = new Card(this, tr("start.options"));
  addOptions(card, frame, true, [this] {
    frame_.applySettings();
    frame_.CallAfter([frame = &frame_] { frame->showOptions(); });
  });
  all->Add(card, 0, wxEXPAND | wxALL, FromDIP(12));
  all->AddStretchSpacer();
  all->Add(new Button(this, tr("back"), Icon::Back, [this, back] {
    frame_.applySettings();
    frame_.settings.write();
    back();
  }), 0, wxLEFT | wxBOTTOM, FromDIP(12));
  SetSizer(all);
}

GameOptionsDialog::GameOptionsDialog(MainFrame& frame) : wxDialog(&frame, wxID_ANY, w(tr("start.options"))) {
  auto* page = fillDialog(this, wxSize(480, 260));
  auto* all = new wxBoxSizer(wxVERTICAL);
  auto* card = new Card(page, tr("start.options"));
  addOptions(card, frame, false, {});
  all->Add(card, 1, wxEXPAND | wxALL, FromDIP(12));
  all->Add(new Button(page, tr("close"), Icon::None, [this] { EndModal(wxID_OK); }), 0, wxALIGN_RIGHT | wxRIGHT | wxBOTTOM, FromDIP(12));
  page->SetSizer(all);
  SetMinClientSize(FromDIP(wxSize(480, 230)));
  SetClientSize(FromDIP(wxSize(480, 230)));
  CentreOnParent();
  Layout();
}

// --- End of a game ---

namespace {

// All battles of the last year, and those in `battles` described. `viewer`: whose are marked, or 0.
wxSizer* lastBattlesView(wxWindow* parent, const std::shared_ptr<Session>& session, int viewer, const std::vector<Battle>& battles) {
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  const auto& s = session->state;
  auto* world = new Card(parent, tr("over.year", s.year - 1));
  auto* names = new TextView(world);
  names->setLines(battleList(*session, viewer));
  world->body()->Add(names, 1, wxEXPAND);
  row->Add(world, 5, wxEXPAND | wxRIGHT, parent->FromDIP(kGap));
  auto* own = new Card(parent, tr("info.action"));
  auto* list = new Table(own, {{"", 1, false}}, false);
  own->body()->Add(list, 1, wxEXPAND);
  row->Add(own, 11, wxEXPAND | wxRIGHT, parent->FromDIP(kGap));
  auto* described = new Card(parent, tr("info.report"));
  auto* report = new TextView(described);
  described->body()->Add(report, 1, wxEXPAND);
  row->Add(described, 10, wxEXPAND);

  list->onSelect = [session, battles, report](int i) { report->setLines(battleReport(*session, battles[static_cast<std::size_t>(i)])); };
  std::vector<std::vector<TableCell>> rows;
  for (const auto& b : battles) {
    const bool attacked = viewer != 0 ? b.attacker != viewer : s.country(b.attacker).controller != Controller::Human;
    rows.push_back({{battleSummary(*session, b), attacked ? colour::bad : colour::ink}});
  }
  list->setRows(std::move(rows));
  if (battles.empty()) report->setLines({{tr("info.peace"), Tone::Quiet}});
  else list->select(0);
  return row;
}

}  // namespace

FallenPage::FallenPage(MainFrame& frame, int country, std::function<void()> next) : Page(&frame) {
  const auto& s = frame.session->state;
  auto* all = new wxBoxSizer(wxVERTICAL);
  auto* card = new Card(this);
  auto* label = new Label(card, "", 1.6, true, Label::Align::Centre);
  label->set(tr("over.fallen", s.country(country).ruler, countryName(s, country)), colour::bad);
  label->wrap();
  label->SetMinSize(FromDIP(wxSize(-1, 120)));
  card->body()->Add(label, 0, wxEXPAND | wxALL, FromDIP(8));
  all->Add(card, 0, wxEXPAND | wxALL, FromDIP(12));
  all->Add(lastBattlesView(this, frame.session, country, ownBattles(*frame.session, country)), 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
  all->Add(new Button(this, tr("game.next"), Icon::Next, [&frame, next] { frame.CallAfter(next); }), 0, wxALIGN_RIGHT | wxRIGHT | wxBOTTOM, FromDIP(12));
  SetSizer(all);
}

GameOverPage::GameOverPage(MainFrame& frame) : Page(&frame) {
  const auto& s = frame.session->state;
  const int won = winner(s);
  const bool human = won != 0 && s.country(won).controller == Controller::Human;
  const auto battles = lastBattles(*frame.session);
  auto* all = new wxBoxSizer(wxVERTICAL);
  auto* top = new wxBoxSizer(wxHORIZONTAL);
  auto* card = new Card(this);
  const auto line = [&](const std::string& text, double size, const wxColour& ink, int height) {
    auto* label = new Label(card, text, size, size > 1, Label::Align::Centre);
    label->set(text, ink);
    label->wrap();
    label->SetMinSize(FromDIP(wxSize(-1, height)));
    card->body()->Add(label, 0, wxEXPAND | wxALL, FromDIP(8));
  };
  if (frame.isNetworkGame()) {
    const bool own = won != 0 && won == frame.session->current, stopped = frame.network->stopped;
    line(tr(own ? "over.won" : stopped ? "over.stopped" : s.outcome == Outcome::Draw ? "over.draw" : "over.lost"), 2.0, own || stopped ? colour::good : colour::bad, 40);
    line(own ? tr("over.won.text", s.country(won).ruler, countryName(s, won))
         : stopped ? tr("over.stopped.text")
         : human ? tr("over.winner.human", s.country(won).ruler, countryName(s, won))
         : won != 0 ? tr("over.winner", countryName(s, won))
         : s.outcome == Outcome::Draw ? tr("over.draw.text", kLastYear) : tr("over.lost.text"), 1.2, colour::ink, 80);
    if (human) line(tr(own ? "over.score" : "over.score.winner", score(s, won)), 1.3, colour::navy, 54);
  } else if (human) {
    line(tr("over.won"), 2.0, colour::good, 40);
    line(tr("over.won.text", s.country(won).ruler, countryName(s, won)), 1.2, colour::ink, 80);
    line(tr("over.silence"), 1.0, colour::quiet, 90);
    const int points = score(s, won);
    line(points > 0 ? tr("over.score", points) : tr("over.training"), 1.3, colour::navy, 54);
  } else {
    line(tr(s.outcome == Outcome::Draw ? "over.draw" : "over.lost"), 2.0, colour::bad, 40);
    line(s.outcome == Outcome::Draw ? tr("over.draw.text", kLastYear) : won != 0 ? tr("over.winner", countryName(s, won)) : tr("over.lost.text"), 1.2, colour::ink, 80);
  }
  card->SetMinSize(FromDIP(wxSize(430, -1)));
  top->Add(card, 0, wxEXPAND | wxRIGHT, FromDIP(kGap));
  auto* map = new MapView(this);
  map->show(s, std::vector<bool>(kMaxCountries + 1, true), frame.session->oldOwners);
  top->Add(map, 1, wxEXPAND);
  all->Add(top, 5, wxEXPAND | wxALL, FromDIP(12));
  const int viewer = frame.session->current != 0 ? frame.session->current : human ? won : 0;
  all->Add(lastBattlesView(this, frame.session, viewer, battles), 4, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(new Button(this, tr("graphs"), Icon::Graph, [&frame] { frame.showGraphs(); }), 0, wxRIGHT, FromDIP(kGap));
  if (!frame.isNetworkGame()) buttons->Add(new Button(this, tr("start.hall"), Icon::Table, [&frame] { frame.showHall(); }), 0, wxRIGHT, FromDIP(kGap));
  buttons->AddStretchSpacer();
  buttons->Add(new Button(this, tr("over.menu"), Icon::Next, [&frame] { frame.leaveGame(); }), 0);
  all->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
  SetSizer(all);
}

// --- Graphs ---

GraphDialog::GraphDialog(wxWindow* parent, const GameState& state)
    : wxDialog(parent, wxID_ANY, w(tr("graphs")), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER), state_(state), shown_(kMaxCountries + 1, true) {
  auto* page = fillDialog(this, wxSize(980, 660));
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  auto* left = new wxBoxSizer(wxVERTICAL);
  auto* choice = new Card(page, tr("graphs.show"));
  auto* grid = new wxGridSizer(2, FromDIP(3), FromDIP(3));
  for (int i = 0; i < kParameters; ++i) {
    parameters_.push_back(new Button(choice, tr("graph." + std::to_string(i)), Icon::None, [this, i] { parameter_ = i; update(); }, Button::Look::Small));
    grid->Add(parameters_.back(), 0, wxEXPAND);
  }
  choice->body()->Add(grid, 0, wxEXPAND);
  left->Add(choice, 0, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  auto* countries = new Card(page, tr("graphs.countries"));
  table_ = new Table(countries, {{"", 2}, {tr("column.country"), 7}, {tr("hall.score"), 5, true}});
  table_->onSelect = [this](int) { update(); };
  table_->onDouble = [this](int i, int) { shown_[static_cast<std::size_t>(i + 1)] = !shown_[static_cast<std::size_t>(i + 1)]; update(); };
  table_->onMenu = [this](int i) { shown_[static_cast<std::size_t>(i + 1)] = !shown_[static_cast<std::size_t>(i + 1)]; update(); };
  table_->SetToolTip(w(tr("graphs.tip")));
  countries->body()->Add(table_, 1, wxEXPAND);
  left->Add(countries, 1, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  auto* sets = new wxGridSizer(2, FromDIP(3), FromDIP(3));
  const auto preset = [&](const char* key, std::function<bool(int)> rule) {
    sets->Add(new Button(page, tr(key), Icon::None, [this, rule] {
      for (int c = 1; c <= state_.countryCount; ++c) shown_[static_cast<std::size_t>(c)] = rule(c);
      update();
    }, Button::Look::Small), 0, wxEXPAND);
  };
  preset("graphs.all", [](int) { return true; });
  preset("graphs.none", [](int) { return false; });
  preset("graphs.alive", [this](int c) { return state_.country(c).alive; });
  preset("graphs.humans", [this](int c) { return state_.country(c).controller == Controller::Human; });
  left->Add(sets, 0, wxEXPAND);
  left->SetMinSize(FromDIP(wxSize(300, -1)));
  row->Add(left, 0, wxEXPAND | wxALL, FromDIP(12));

  auto* right = new wxBoxSizer(wxVERTICAL);
  auto* card = new Card(page);
  chart_ = new Chart(card, "", 1);
  card->body()->Add(chart_, 1, wxEXPAND);
  right->Add(card, 1, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(new Button(page, tr("graphs.picture"), Icon::Save, [this] { savePicture(); }), 0, wxRIGHT, FromDIP(kGap));
  buttons->Add(new Button(page, tr("graphs.table"), Icon::Table, [this] { saveTable(); }), 0);
  buttons->AddStretchSpacer();
  buttons->Add(new Button(page, tr("close"), Icon::Exit, [this] { EndModal(wxID_OK); }), 0);
  right->Add(buttons, 0, wxEXPAND);
  row->Add(right, 1, wxEXPAND | wxTOP | wxRIGHT | wxBOTTOM, FromDIP(12));
  page->SetSizer(row);
  Layout();
  update();
}

void GraphDialog::update() {
  for (int i = 0; i < kParameters; ++i) parameters_[static_cast<std::size_t>(i)]->setPressed(i == parameter_);
  std::vector<std::vector<TableCell>> rows;
  std::vector<Curve> curves;
  for (int c = 1; c <= state_.countryCount; ++c) {
    const bool on = shown_[static_cast<std::size_t>(c)];
    const auto& k = state_.country(c);
    std::vector<TableCell> row{{on ? "✓" : "", colour::ink, true}, {countryName(state_, c), k.alive ? colour::ink : colour::quiet, k.controller == Controller::Human},
                               {k.alive ? std::to_string(scoreIfWon(state_, c)) : "–", k.alive ? colour::ink : colour::quiet}};
    row[0].swatch = countryColour(c);
    if (on) row[0].ink = countryColour(c).GetLuminance() > 0.5 ? *wxBLACK : *wxWHITE;
    rows.push_back(std::move(row));
    if (!on) continue;
    Curve curve{{}, countryColour(c), c - 1 == table_->selected()};
    for (const auto& year : state_.history) curve.values.push_back(figure(year[static_cast<std::size_t>(c - 1)], parameter_));
    curves.push_back(std::move(curve));
  }
  table_->setRows(std::move(rows));
  chart_->set(tr("graph." + std::to_string(parameter_)), std::move(curves));
}

void GraphDialog::savePicture() {
  wxFileDialog dialog(this, w(tr("graphs.picture")), "", w(tr("graph." + std::to_string(parameter_)) + ".png"), "PNG (*.png)|*.png", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (dialog.ShowModal() != wxID_OK) return;
  const wxLogNull quiet;
  if (!chart_->picture(chart_->GetClientSize()).SaveFile(dialog.GetPath(), wxBITMAP_TYPE_PNG)) tell(this, tr("error.write", u(dialog.GetPath())));
}

void GraphDialog::saveTable() {
  wxFileDialog dialog(this, w(tr("graphs.table")), "", w(tr("graphs") + ".csv"), "CSV (*.csv)|*.csv", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
  if (dialog.ShowModal() != wxID_OK) return;
  std::string out = "\xEF\xBB\xBF" + tr("graphs.year") + ";" + tr("column.country");
  for (int i = 0; i < kParameters; ++i) out += ";" + tr("graph." + std::to_string(i));
  out += "\r\n";
  for (std::size_t y = 0; y < state_.history.size(); ++y)
    for (int c = 1; c <= state_.countryCount; ++c) {
      out += std::to_string(y + 1) + ";" + countryName(state_, c);
      for (int i = 0; i < kParameters; ++i) out += ";" + std::to_string(static_cast<int>(figure(state_.history[y][static_cast<std::size_t>(c - 1)], i)));
      out += "\r\n";
    }
  if (!writeFile(u(dialog.GetPath()), out)) tell(this, tr("error.write", u(dialog.GetPath())));
}

// --- Help ---

HelpDialog::HelpDialog(wxWindow* parent, const std::string& topic)
    : wxDialog(parent, wxID_ANY, w(tr("help")), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
  static const std::vector<std::string> kTopics{"start", "information", "economy", "science", "borders", "generals", "battles", "score", "hotseat", "network"};
  auto* page = fillDialog(this, wxSize(880, 600));
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  auto* card = new Card(page, tr("help.topics"));
  auto* list = new Table(card, {{"", 1}}, false);
  std::vector<std::vector<TableCell>> rows;
  for (const auto& t : kTopics) rows.push_back({{tr("help." + t + ".title")}});
  list->setRows(std::move(rows));
  card->body()->Add(list, 1, wxEXPAND);
  card->SetMinSize(FromDIP(wxSize(220, -1)));
  row->Add(card, 0, wxEXPAND | wxALL, FromDIP(12));
  auto* right = new wxBoxSizer(wxVERTICAL);
  auto* sheet = new Card(page);
  auto* text = new TextView(sheet);
  sheet->body()->Add(text, 1, wxEXPAND);
  right->Add(sheet, 1, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  right->Add(new Button(page, tr("close"), Icon::Exit, [this] { EndModal(wxID_OK); }), 0, wxALIGN_RIGHT);
  row->Add(right, 1, wxEXPAND | wxTOP | wxRIGHT | wxBOTTOM, FromDIP(12));
  page->SetSizer(row);
  list->onSelect = [text](int i) {
    const auto& t = kTopics[static_cast<std::size_t>(i)];
    text->setLines({{tr("help." + t + ".title"), Tone::Title, true}, {""}, {tr("help." + t)}});
  };
  const auto at = std::find(kTopics.begin(), kTopics.end(), topic);
  list->select(at == kTopics.end() ? 0 : static_cast<int>(at - kTopics.begin()));
  Layout();
}

}  // namespace general::ui

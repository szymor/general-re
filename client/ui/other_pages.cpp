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

OptionsPage::OptionsPage(MainFrame& frame, std::function<void()> back) : Page(&frame), frame_(frame) {
  auto* all = new wxBoxSizer(wxVERTICAL);
  auto& settings = frame.settings;
  const auto choice = [&](wxWindow* parent, wxSizer* sizer, const char* title, const wxArrayString& names, int selected, std::function<void(int)> chosen) {
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(new Label(parent, tr(title), 1.0, true), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(8));
    auto* box = new wxChoice(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, names);
    box->SetSelection(selected);
    box->Bind(wxEVT_CHOICE, [chosen](wxCommandEvent& e) { chosen(e.GetSelection()); });
    row->Add(box, 0, wxALIGN_CENTRE_VERTICAL);
    sizer->Add(row, 0, wxEXPAND | wxBOTTOM, FromDIP(6));
  };
  const auto toggle = [&](Card* card, const char* key, bool standard) {
    auto* box = new Toggle(card, tr(std::string("option.") + key), settings.flag(key, standard));
    box->onChange([this, box, key] { frame_.settings.set(key, box->on()); });
    card->body()->Add(box, 0, wxEXPAND | wxBOTTOM, FromDIP(2));
    if (const auto text = std::string("option.") + key + ".text"; Texts::get().has(text)) {
      auto* note = new Label(card, tr(text), 0.95);
      note->set(tr(text), colour::quiet);
      note->wrap();
      note->SetMinSize(FromDIP(wxSize(-1, std::string(key) == "die_after_move" ? 74 : 38)));
      card->body()->Add(note, 0, wxEXPAND | wxLEFT | wxBOTTOM, FromDIP(8));
    }
  };

  auto* general = new Card(this, tr("options.program"));
  wxArrayString languages;
  int current = 0;
  for (const auto& code : Texts::languages()) {
    if (code == Texts::get().language()) current = static_cast<int>(languages.size());
    languages.push_back(w(Texts::all(code).at("language")));
  }
  choice(general, general->body(), "option.language", languages, current, [this](int i) {
    frame_.settings.set("language", Texts::languages()[static_cast<std::size_t>(i)]);
    frame_.applySettings();
    frame_.CallAfter([frame = &frame_] { frame->showOptions(); });
  });
  toggle(general, "hints", true);
  toggle(general, "remember_tab", false);
  toggle(general, "skip_ready", true);
  toggle(general, "save_on_exit", false);
  if (Music::available()) {
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    auto* on = new Toggle(general, tr("option.music"), settings.flag("music", true));
    row->Add(on, 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(16));
    row->Add(new Label(general, tr("option.volume")), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(8));
    auto* volume = new Slider(general, 0, 100, std::clamp(settings.number("music_volume", 50), 0, 100), {});
    volume->SetMinSize(FromDIP(wxSize(200, 24)));
    volume->Enable(on->on());
    row->Add(volume, 0, wxALIGN_CENTRE_VERTICAL);
    on->onChange([this, on, volume] {
      frame_.settings.set("music", on->on());
      volume->Enable(on->on());
      frame_.applyMusic();
    });
    volume->onChange([this, volume] {
      frame_.settings.set("music_volume", volume->value());
      frame_.applyMusic();
    });
    general->body()->Add(row, 0, wxEXPAND | wxTOP, FromDIP(4));
    auto* own = new Label(general, "", 0.95);
    own->set(tr("option.music.text", MainFrame::dataPath("music")), colour::quiet);
    own->wrap();
    own->SetMinSize(FromDIP(wxSize(-1, 38)));
    general->body()->Add(own, 0, wxEXPAND | wxLEFT, FromDIP(8));
  }
  all->Add(general, 0, wxEXPAND | wxALL, FromDIP(12));

  auto* rules = new Card(this, tr("options.rules"));
  wxArrayString scripts;
  std::vector<std::string> names;
  current = 0;
  for (const auto& name : frame.library.names()) {
    if (name == "example") continue;  // only shows how to write one
    if (name == frame.computerScript()) current = static_cast<int>(names.size());
    names.push_back(name);
    scripts.push_back(w(scriptTitle(name)));
  }
  choice(rules, rules->body(), "option.ai", scripts, current, [this, names](int i) { frame_.settings.set("ai", names[static_cast<std::size_t>(i)]); });
  auto* folder = new Label(rules, "", 0.95);
  folder->set(tr("option.ai.text", MainFrame::dataPath("scripts")), colour::quiet);
  folder->wrap();
  folder->SetMinSize(FromDIP(wxSize(-1, 38)));
  rules->body()->Add(folder, 0, wxEXPAND | wxLEFT | wxBOTTOM, FromDIP(8));
  toggle(rules, "die_after_move", true);
  toggle(rules, "population_to_winner", false);
  all->Add(rules, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
  all->AddStretchSpacer();
  all->Add(new Button(this, tr("back"), Icon::Back, [this, back] {
    frame_.applySettings();
    frame_.settings.write();
    back();
  }), 0, wxLEFT | wxBOTTOM, FromDIP(12));
  SetSizer(all);
}

// --- End of a game ---

GameOverPage::GameOverPage(MainFrame& frame) : Page(&frame) {
  const auto& s = frame.session->state;
  const int won = winner(s);
  const bool human = won != 0 && s.country(won).controller == Controller::Human;
  auto* all = new wxBoxSizer(wxHORIZONTAL);
  auto* left = new wxBoxSizer(wxVERTICAL);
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
  left->Add(card, 0, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  auto* last = new Card(this, tr("over.year", s.year - 1));
  auto* text = new TextView(last);
  text->setLines(battleList(*frame.session, 0));
  last->body()->Add(text, 1, wxEXPAND);
  left->Add(last, 1, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  auto* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->Add(new Button(this, tr("graphs"), Icon::Graph, [&frame] { frame.showGraphs(); }), 0, wxRIGHT, FromDIP(kGap));
  if (!frame.isNetworkGame()) buttons->Add(new Button(this, tr("start.hall"), Icon::Table, [&frame] { frame.showHall(); }), 0, wxRIGHT, FromDIP(kGap));
  buttons->AddStretchSpacer();
  buttons->Add(new Button(this, tr("over.menu"), Icon::Next, [&frame] { frame.leaveGame(); }), 0);
  left->Add(buttons, 0, wxEXPAND);
  left->SetMinSize(FromDIP(wxSize(430, -1)));
  all->Add(left, 0, wxEXPAND | wxALL, FromDIP(12));
  auto* map = new MapView(this);
  map->show(s, std::vector<bool>(kMaxCountries + 1, true), frame.session->oldOwners);
  all->Add(map, 1, wxEXPAND | wxTOP | wxRIGHT | wxBOTTOM, FromDIP(12));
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

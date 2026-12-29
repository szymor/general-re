#include "client/ui/network_pages.h"

#include <wx/textdlg.h>

#include <algorithm>

#include "client/core/orders.h"
#include "client/core/texts.h"
#include "default_server.h"
#include "engine/game.h"

namespace general::ui {

using Change = NetworkClient::Change;
using Stage = NetworkClient::Stage;

std::string clockText(int seconds) { return u(wxString::Format("%d:%02d", seconds / 60, seconds % 60)); }

const net::Address& officialServer() {
  static const net::Address server = [] {
    net::Address a;
    net::Address::parse(GENERAL_DEFAULT_SERVER, a);
    return a;
  }();
  return server;
}

namespace {

std::string trimmed(const wxTextCtrl* field) { return u(field->GetValue().Trim().Trim(false)); }

std::string turnText(int minutes) { return minutes == 0 ? tr("room.minutes.none") : tr("room.minutes", minutes); }

Label* wrapped(wxWindow* parent, const std::string& text, int height, const wxColour& ink = colour::ink) {
  auto* label = new Label(parent, text);
  label->set(text, ink);
  label->wrap();
  label->SetMinSize(label->FromDIP(wxSize(-1, height)));
  return label;
}

// --- Connecting ---

class ConnectPage : public Page, public NetworkView {
public:
  ConnectPage(MainFrame& frame, const std::string& note) : Page(&frame), frame_(frame) {
    auto* all = new wxBoxSizer(wxVERTICAL);
    all->AddStretchSpacer();
    auto* card = new Card(this, tr("start.network"));
    const auto field = [&](const char* title, wxTextCtrl*& control, const std::string& value, int letters, Button* beside = nullptr) {
      card->body()->Add(new Label(card, tr(title), 1.0, true), 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(8));
      control = textField(card, value);
      control->SetMaxLength(static_cast<unsigned long>(letters));
      auto* line = new wxBoxSizer(wxHORIZONTAL);
      line->Add(control, 1, wxALIGN_CENTRE_VERTICAL);
      if (beside != nullptr) line->Add(beside, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT, FromDIP(kGap));
      card->body()->Add(line, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(8));
    };
    const auto known = frame.settings.text("net.address", "");
    const bool hasOfficial = !officialServer().host.empty();
    if (hasOfficial) official_ = new Button(card, tr("net.official"), Icon::None, [this] { suggestOfficial(); });
    field("net.address", address_, known.empty() && hasOfficial ? officialServer().text() : known, 320, official_);
    address_->Bind(wxEVT_TEXT, [this](wxCommandEvent& e) {
      showWhetherOfficial();
      e.Skip();
    });
    showWhetherOfficial();
    address_->SetToolTip(w(tr("net.address.tip")));
    field("net.nickname", name_, frame.settings.text("net.nickname", ""), net::kNicknameLetters);
    status_ = wrapped(card, note, 60, colour::bad);  // room for what goes on; empty at first
    card->body()->Add(status_, 0, wxEXPAND | wxALL, FromDIP(8));
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(connect_ = new Button(card, tr("net.connect"), Icon::Globe, [this] { connect(); }), 0, wxRIGHT, FromDIP(kGap));
    if (frame.savedTicket()) row->Add(return_ = new Button(card, tr("net.return"), Icon::Next, [this] { frame_.returnToGame(); }), 0, wxRIGHT, FromDIP(kGap));
    row->AddStretchSpacer();
    row->Add(new Button(card, tr("help"), Icon::Help, [this] { frame_.showHelp("network"); }), 0, wxRIGHT, FromDIP(kGap));
    row->Add(new Button(card, tr("back"), Icon::Back, [this] { frame_.leaveNetwork(); }), 0);
    card->body()->Add(row, 0, wxEXPAND | wxALL, FromDIP(8));
    card->SetMinSize(FromDIP(wxSize(600, -1)));
    all->Add(card, 0, wxALIGN_CENTRE);
    all->AddStretchSpacer();
    SetSizer(all);
    Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
      if (e.GetKeyCode() == WXK_RETURN && connect_->IsEnabled() && (address_->HasFocus() || name_->HasFocus())) connect();
      else e.Skip();
    });
    // The address is usually right already, and is seen from its beginning without the focus.
    CallAfter([this] {
      name_->SetFocus();
      name_->SetInsertionPointEnd();
      address_->SetInsertionPoint(0);
    });
    changed(Change::Room);
  }

  void changed(Change) override {
    const bool busy = frame_.network->stage() == Stage::Connecting;
    connect_->Enable(!busy);
    if (return_ != nullptr) return_->Enable(!busy);
    if (busy) status_->set(tr("net.connecting", frame_.network->address().text()), colour::accent);
  }

private:
  void connect() {
    net::Address address;
    const auto name = trimmed(name_);
    if (!net::Address::parse(trimmed(address_), address)) return status_->set(tr("net.address.wrong"), colour::bad);
    if (name.empty()) return status_->set(tr("refused.net.5"), colour::bad);
    // The official server is not kept, so that a later version can suggest another one.
    frame_.settings.set("net.address", address.leadsTo(officialServer()) ? "" : trimmed(address_));
    frame_.settings.set("net.nickname", name);
    frame_.connectTo(address);
    changed(Change::Room);
  }

  void suggestOfficial() {
    address_->SetValue(w(officialServer().text()));
    address_->SetInsertionPoint(0);
    name_->SetFocus();
    name_->SetInsertionPointEnd();
  }

  void showWhetherOfficial() {
    net::Address address;
    if (official_ != nullptr) official_->Enable(!net::Address::parse(trimmed(address_), address) || !address.leadsTo(officialServer()));
  }

  MainFrame& frame_;
  wxTextCtrl *address_, *name_;
  Label* status_;
  Button *connect_, *return_ = nullptr, *official_ = nullptr;
};

// --- The list of rooms ---

class LobbyPage : public Page, public NetworkView {
public:
  explicit LobbyPage(MainFrame& frame) : Page(&frame), frame_(frame), timer_(this) {
    const auto& client = *frame.network;
    auto* all = new wxBoxSizer(wxVERTICAL);
    auto* server = new Card(this, client.welcome.name);
    server->body()->Add(wrapped(server, client.welcome.message.empty() ? client.address().text() : client.welcome.message, 40), 0, wxEXPAND);
    server->body()->Add(wrapped(server, tr("net.fingerprint", client.serverFingerprint), 20, colour::quiet), 0, wxEXPAND | wxTOP, FromDIP(4));
    all->Add(server, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(12));
    auto* card = new Card(this, tr("net.rooms"));
    table_ = new Table(card, {{tr("room.name"), 7}, {tr("room.state"), 4}, {tr("room.players"), 3, true}, {tr("room.countries"), 3, true}, {tr("room.map"), 3, true}, {tr("room.turn"), 4}, {tr("room.password"), 3}});
    table_->onSelect = [this](int) { enable(); };
    table_->onDouble = [this](int, int) { join(); };
    card->body()->Add(table_, 1, wxEXPAND);
    all->Add(card, 1, wxEXPAND | wxALL, FromDIP(12));
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(join_ = new Button(this, tr("net.join"), Icon::Next, [this] { join(); }), 0, wxRIGHT, FromDIP(kGap));
    row->Add(new Button(this, tr("net.new"), Icon::New, [this] { if (givesUpOldGame()) frame_.showRoomOptions(true); }), 0, wxRIGHT, FromDIP(kGap));
    row->Add(new Button(this, tr("net.refresh"), Icon::Refresh, [this] { frame_.network->listRooms(); }), 0);
    row->AddStretchSpacer();
    row->Add(new Button(this, tr("help"), Icon::Help, [this] { frame_.showHelp("network"); }), 0, wxRIGHT, FromDIP(kGap));
    row->Add(new Button(this, tr("net.disconnect"), Icon::Exit, [this] { frame_.leaveNetwork(); }), 0);
    all->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizer(all);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { frame_.network->listRooms(); });
    timer_.Start(4000);
    show();
  }

  void changed(Change change) override {
    if (change == Change::Rooms) show();
  }

private:
  void show() {
    const auto* old = chosen();
    const auto keep = old != nullptr ? old->room : 0;
    rooms_ = frame_.network->rooms;
    // Those that can be joined first.
    std::stable_sort(rooms_.begin(), rooms_.end(), [](const auto& a, const auto& b) { return a.phase < b.phase; });
    std::vector<std::vector<TableCell>> rows;
    int at = -1;
    for (const auto& r : rooms_) {
      const auto ink = r.phase == net::Phase::Waiting ? colour::ink : colour::quiet;
      if (r.room == keep) at = static_cast<int>(rows.size());
      const auto state = r.phase == net::Phase::Waiting ? tr("room.waiting") : r.phase == net::Phase::Over ? tr("room.over") : tr("year", r.year);
      rows.push_back({{r.name, ink, r.phase == net::Phase::Waiting}, {state, ink},
                      {r.phase == net::Phase::Waiting ? std::to_string(r.players) + " / " + std::to_string(r.places) : std::to_string(r.players), ink},
                      {r.countries == 0 ? "10–20" : std::to_string(r.countries), ink}, {std::to_string(r.width), ink}, {turnText(r.minutes), ink}, {r.password ? "✓" : "", ink}});
    }
    if (rows.empty()) rows.push_back({{tr("net.rooms.none"), colour::quiet}});
    table_->setRows(std::move(rows));
    table_->select(at >= 0 ? at : rooms_.empty() ? -1 : 0);
    enable();
  }
  const net::RoomInfo* chosen() const {
    const int i = table_->selected();
    return i >= 0 && i < static_cast<int>(rooms_.size()) ? &rooms_[static_cast<std::size_t>(i)] : nullptr;
  }
  void enable() {
    const auto* r = chosen();
    const bool mine = r != nullptr && r->room == ownRoom();
    join_->setLabel(tr(mine ? "net.return" : "net.join"));
    join_->Enable(mine || (r != nullptr && r->phase == net::Phase::Waiting && r->players < r->places));
    Layout();
  }
  // The running game on this server that the player may return to; 0: none.
  std::uint32_t ownRoom() const {
    const auto ticket = frame_.savedTicket();
    return ticket && ticket->address == frame_.network->address().text() ? ticket->room : 0;
  }
  bool givesUpOldGame() {
    const auto own = ownRoom();
    const bool running = std::any_of(rooms_.begin(), rooms_.end(), [&](const auto& r) { return r.room == own && r.phase == net::Phase::Playing; });
    return !running || ask(this, tr("net.give.up"));
  }
  void join() {
    const auto* r = chosen();
    if (r == nullptr || !join_->IsEnabled()) return;
    if (r->room == ownRoom()) return frame_.returnToGame();
    if (!givesUpOldGame()) return;
    const auto room = r->room;
    std::string password;
    if (r->password) {
      wxPasswordEntryDialog dialog(&frame_, w(tr("net.password.ask")), w(tr("title")));
      dialog.SetMaxLength(25);
      if (auto* cancel = dialog.FindWindow(wxID_CANCEL)) cancel->SetLabel(w(tr("back")));
      if (dialog.ShowModal() != wxID_OK) return;
      password = u(dialog.GetValue());
    }
    frame_.network->join(room, frame_.settings.text("net.nickname", ""), password);
  }
  MainFrame& frame_;
  wxTimer timer_;
  Table* table_;
  Button* join_;
  std::vector<net::RoomInfo> rooms_;
};

// --- Options of a room ---

class RoomOptionsPage : public Page {
public:
  RoomOptionsPage(MainFrame& frame, bool newRoom) : Page(&frame), frame_(frame), new_(newRoom) {
    auto& s = frame.settings;
    net::RoomOptions o;
    if (newRoom) {
      o.name = s.text("room.name", tr("room.name.first", s.text("net.nickname", "")));
      o.players = s.number("room.players", o.players);
      o.countries = s.number("room.countries", o.countries);
      o.width = s.number("room.width", o.width);
      o.round = s.flag("room.round", o.round);
      o.minutes = s.number("room.minutes", o.minutes);
      o.script = s.text("room.script", o.script);
      o.randomCount = s.flag("room.random", o.randomCount);
      o.notNeighbours = s.flag("room.not_neighbours", o.notNeighbours);
      o.notInCorner = s.flag("room.not_in_corner", o.notInCorner);
      o.threeNeighbours = s.flag("room.three_neighbours", o.threeNeighbours);
      o.dieAfterMove = s.flag("room.die_after_move", o.dieAfterMove);
      o.populationToWinner = s.flag("room.population_to_winner", o.populationToWinner);
      o.showCountries = s.flag("room.show_countries", o.showCountries);
    } else {
      o = frame.network->room.options;
    }
    auto* all = new wxBoxSizer(wxVERTICAL);
    auto* columns = new wxBoxSizer(wxHORIZONTAL);
    auto* left = new Card(this, tr(newRoom ? "net.new" : "room.options"));
    left->body()->Add(new Label(left, tr("room.name"), 1.0, true), 0, wxEXPAND);
    name_ = textField(left, o.name);
    name_->SetMaxLength(40);
    left->body()->Add(name_, 0, wxEXPAND | wxTOP | wxBOTTOM, FromDIP(4));
    if (newRoom) {
      left->body()->Add(new Label(left, tr("room.password.new"), 1.0, true), 0, wxEXPAND);
      password_ = textField(left, "");
      password_->SetMaxLength(25);
      left->body()->Add(password_, 0, wxEXPAND | wxTOP | wxBOTTOM, FromDIP(4));
    }
    const auto slider = [&](Label*& label, Slider*& control, int low, int high, int value) {
      label = new Label(left, "", 1.0, true);
      control = new Slider(left, low, high, std::clamp(value, low, high), [this] { changed(); });
      left->body()->Add(label, 0, wxEXPAND | wxTOP, FromDIP(4));
      left->body()->Add(control, 0, wxEXPAND | wxBOTTOM, FromDIP(4));
    };
    slider(playersText_, players_, 1, kMaxCountries, o.players);
    slider(countriesText_, countries_, 2, kMaxCountries, o.countries);
    slider(widthText_, width_, kMinWidth, kMaxWidth, o.width);
    round_ = new Toggle(left, tr("room.round"), o.round);
    round_->onChange([this] { changed(); });
    round_->SetToolTip(w(tr("new.round.tip")));
    left->body()->Add(round_, 0, wxEXPAND | wxBOTTOM, FromDIP(4));
    slider(minutesText_, minutes_, 0, net::kMostMinutes, o.minutes);
    columns->Add(left, 1, wxEXPAND | wxRIGHT, FromDIP(12));

    auto* right = new wxBoxSizer(wxVERTICAL);
    auto* places = new Card(this, tr("room.placement"));
    places->body()->Add(wrapped(places, tr("room.placement.text"), 40, colour::quiet), 0, wxEXPAND | wxBOTTOM, FromDIP(4));
    const auto toggle = [&](Card* card, const char* key, bool on) {
      auto* box = new Toggle(card, tr(key), on);
      box->onChange([this] { changed(); });
      card->body()->Add(box, 0, wxEXPAND | wxBOTTOM, FromDIP(4));
      return box;
    };
    notNeighbours_ = toggle(places, "room.not_neighbours", o.notNeighbours);
    notInCorner_ = toggle(places, "room.not_in_corner", o.notInCorner);
    threeNeighbours_ = toggle(places, "room.three_neighbours", o.threeNeighbours);
    random_ = toggle(places, "room.random", o.randomCount);
    right->Add(places, 1, wxEXPAND | wxBOTTOM, FromDIP(kGap));
    auto* rules = new Card(this, tr("room.rules"));
    dieAfterMove_ = toggle(rules, "option.die_after_move", o.dieAfterMove);
    populationToWinner_ = toggle(rules, "option.population_to_winner", o.populationToWinner);
    showCountries_ = toggle(rules, "room.show_countries", o.showCountries);
    showCountries_->SetToolTip(w(tr("room.show_countries.tip")));
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(new Label(rules, tr("option.ai"), 1.0, true), 0, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(8));
    wxArrayString names;
    int at = 0;
    for (const auto& script : frame.network->welcome.scripts) {
      if (script == o.script) at = static_cast<int>(names.size());
      names.push_back(w(scriptTitle(script)));
    }
    script_ = new wxChoice(rules, wxID_ANY, wxDefaultPosition, wxDefaultSize, names);
    script_->SetSelection(at);
    row->Add(script_, 0, wxALIGN_CENTRE_VERTICAL);
    rules->body()->Add(row, 0, wxEXPAND | wxTOP, FromDIP(4));
    right->Add(rules, 1, wxEXPAND);
    columns->Add(right, 1, wxEXPAND);
    all->Add(columns, 1, wxEXPAND | wxALL, FromDIP(12));
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(new Button(this, tr(newRoom ? "room.create" : "room.apply"), Icon::New, [this] { finish(); }), 0);
    buttons->AddStretchSpacer();
    buttons->Add(new Button(this, tr("back"), Icon::Back, [this] { frame_.showNetwork(); }), 0);
    all->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizer(all);
    changed();
  }

private:
  void changed() {
    const int countries = random_->on() ? 10 : countries_->value();
    countries_->Enable(!random_->on());
    notInCorner_->Enable(!round_->on());  // a round world has none
    players_->setRange(1, countries);
    playersText_->set(tr("room.most.players", players_->value()));
    countriesText_->set(random_->on() ? tr("new.countries", "10–20") : tr("new.countries", countries_->value()));
    widthText_->set(tr("new.width", width_->value(), width_->value() * width_->value()));
    minutesText_->set(tr("room.turn.length", turnText(minutes_->value())));
  }

  void finish() {
    net::RoomOptions o;
    o.name = trimmed(name_);
    o.players = players_->value();
    o.countries = countries_->value();
    o.width = width_->value();
    o.round = round_->on();
    o.minutes = minutes_->value();
    o.randomCount = random_->on();
    o.notNeighbours = notNeighbours_->on();
    o.notInCorner = notInCorner_->on();
    o.threeNeighbours = threeNeighbours_->on();
    o.dieAfterMove = dieAfterMove_->on();
    o.populationToWinner = populationToWinner_->on();
    o.showCountries = showCountries_->on();
    const auto& scripts = frame_.network->welcome.scripts;
    if (const int i = script_->GetSelection(); i >= 0 && i < static_cast<int>(scripts.size())) o.script = scripts[static_cast<std::size_t>(i)];
    if (!o.valid()) return tell(this, tr("refused.net.11"));
    auto& s = frame_.settings;
    s.set("room.name", o.name);
    s.set("room.players", o.players);
    s.set("room.countries", o.countries);
    s.set("room.width", o.width);
    s.set("room.round", o.round);
    s.set("room.minutes", o.minutes);
    s.set("room.script", o.script);
    s.set("room.random", o.randomCount);
    s.set("room.not_neighbours", o.notNeighbours);
    s.set("room.not_in_corner", o.notInCorner);
    s.set("room.three_neighbours", o.threeNeighbours);
    s.set("room.die_after_move", o.dieAfterMove);
    s.set("room.population_to_winner", o.populationToWinner);
    s.set("room.show_countries", o.showCountries);
    if (new_) return frame_.network->createRoom(s.text("net.nickname", ""), o, u(password_->GetValue()));
    frame_.network->setOptions(o);
    frame_.showNetwork();
  }

  MainFrame& frame_;
  bool new_;
  wxTextCtrl *name_, *password_ = nullptr;
  Label *playersText_, *countriesText_, *widthText_, *minutesText_;
  Slider *players_, *countries_, *width_, *minutes_;
  Toggle *round_, *notNeighbours_, *notInCorner_, *threeNeighbours_, *random_, *dieAfterMove_, *populationToWinner_, *showCountries_;
  wxChoice* script_;
};

// --- Waiting for the start ---

class WaitingPage : public Page, public NetworkView {
public:
  explicit WaitingPage(MainFrame& frame) : Page(&frame), frame_(frame) {
    auto* all = new wxBoxSizer(wxVERTICAL);
    auto* columns = new wxBoxSizer(wxHORIZONTAL);
    company_ = new Company(this, frame);
    columns->Add(company_, 3, wxEXPAND | wxRIGHT, FromDIP(12));
    card_ = new Card(this, tr("room.options"));
    options_ = new TextView(card_);
    card_->body()->Add(options_, 1, wxEXPAND);
    columns->Add(card_, 2, wxEXPAND);
    all->Add(columns, 1, wxEXPAND | wxALL, FromDIP(12));
    status_ = new Label(this, "", 1.1, true);
    all->Add(status_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    const auto button = [&](const char* key, Icon icon, std::function<void()> action) {
      auto* b = new Button(this, tr(key), icon, std::move(action));
      row->Add(b, 0, wxRIGHT, FromDIP(kGap));
      return b;
    };
    start_ = button("room.start", Icon::Next, [this] {
      starting_ = true;
      frame_.network->start();
      changed(Change::Room);
    });
    ready_ = button("room.ready", Icon::Next, [this] {
      const auto* p = frame_.network->player(frame_.network->me);
      frame_.network->setReady(p == nullptr || !p->ready);
    });
    change_ = button("room.change", Icon::Options, [this] { frame_.showRoomOptions(false); });
    remove_ = button("room.remove", Icon::Exit, [this] {
      const int id = company_->selectedPlayer();
      const auto* p = frame_.network->player(id);
      if (p != nullptr && ask(this, tr("room.remove.ask", p->name))) frame_.network->removePlayer(id);
    });
    row->AddStretchSpacer();
    row->Add(new Button(this, tr("room.leave"), Icon::Back, [this] { frame_.leaveRoom(); }), 0);
    all->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizer(all);
    changed(Change::Room);
    company_->refreshChat();
  }

  void changed(Change change) override {
    const auto& client = *frame_.network;
    if (change == Change::Chat) return company_->refreshChat();
    if (change == Change::Refused) starting_ = false;
    company_->refreshPlayers();
    const bool host = client.isHost(), lost = client.isLost();
    const auto& players = client.room.players;
    const bool all = std::all_of(players.begin(), players.end(), [&](const auto& p) { return p.connected && (p.ready || p.id == client.room.host); });
    const auto* own = client.player(client.me);
    start_->Show(host);
    change_->Show(host);
    remove_->Show(host);
    ready_->Show(!host);
    start_->Enable(all && !lost && !starting_);
    change_->Enable(!lost && !starting_);
    remove_->Enable(!lost && !starting_ && players.size() > 1);
    ready_->Enable(!lost);
    ready_->setLabel(tr(own != nullptr && own->ready ? "room.not.ready" : "room.ready"));
    if (lost) status_->set(tr("net.lost"), colour::bad);
    else if (starting_) status_->set(tr("room.starting"), colour::accent);
    else if (host) status_->set(tr(all ? "room.may.start" : "room.others.ready"), all ? colour::good : colour::ink);
    else status_->set(tr(own != nullptr && own->ready ? "room.wait.host" : "room.press.ready"), colour::ink);
    const auto& o = client.room.options;
    card_->setTitle(o.name);
    std::vector<Line> lines{{tr("room.most.players", o.players)},
                            {o.randomCount ? tr("new.countries", "10–20") : tr("new.countries", o.countries)},
                            {tr("new.width", o.width, o.width * o.width)},
                            {tr(o.round ? "room.round" : "room.square")},
                            {tr("room.turn.length", turnText(o.minutes))},
                            {tr("option.ai") + ": " + scriptTitle(o.script)},
                            {""},
                            {tr("room.placement.text"), Tone::Quiet}};
    const auto option = [&](bool on, const char* key) { lines.push_back({(on ? "✓ " : "– ") + tr(key), on ? Tone::Plain : Tone::Quiet}); };
    option(o.notNeighbours, "room.not_neighbours");
    if (!o.round) option(o.notInCorner, "room.not_in_corner");
    option(o.threeNeighbours, "room.three_neighbours");
    lines.push_back({""});
    option(o.dieAfterMove, "option.die_after_move");
    option(o.populationToWinner, "option.population_to_winner");
    option(o.showCountries, "room.show_countries");
    options_->setLines(lines);
    Layout();
  }

private:
  MainFrame& frame_;
  Company* company_;
  Card* card_;
  TextView* options_;
  Label* status_;
  Button *start_, *ready_, *change_, *remove_;
  bool starting_ = false;
};

}  // namespace

// --- Players and chat ---

Company::Company(wxWindow* parent, MainFrame& frame) : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL | wxNO_BORDER | wxFULL_REPAINT_ON_RESIZE), frame_(frame) {
  SetBackgroundStyle(wxBG_STYLE_PAINT);
  Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
    wxPaintDC dc(this);
    paintBehind(dc, this);
  });
  auto* all = new wxBoxSizer(wxVERTICAL);
  auto* list = new Card(this, tr("room.players"));
  players_ = new Table(list, {{tr("hall.name"), 6}, {tr("column.country"), 5}, {"", 1}, {tr("room.state"), 6}});
  list->body()->Add(players_, 1, wxEXPAND);
  all->Add(list, 2, wxEXPAND | wxBOTTOM, FromDIP(kGap));
  auto* talk = new Card(this, tr("chat"));
  chat_ = new TextView(talk);
  talk->body()->Add(chat_, 1, wxEXPAND | wxBOTTOM, FromDIP(4));
  auto* row = new wxBoxSizer(wxHORIZONTAL);
  entry_ = new wxTextCtrl(talk, wxID_ANY, w(frame.chatDraft), wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
  entry_->SetBackgroundColour(colour::field);
  entry_->SetForegroundColour(colour::ink);
  entry_->SetMaxLength(net::kChatLetters);
  entry_->SetInsertionPointEnd();
  entry_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { frame_.chatDraft = u(entry_->GetValue()); });
  entry_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { say(); });
  row->Add(entry_, 1, wxALIGN_CENTRE_VERTICAL | wxRIGHT, FromDIP(4));
  row->Add(new Button(talk, tr("chat.send"), Icon::Next, [this] { say(); }), 0);
  talk->body()->Add(row, 0, wxEXPAND);
  all->Add(talk, 3, wxEXPAND);
  SetSizer(all);
}

void Company::say() {
  const auto text = trimmed(entry_);
  if (text.empty() || frame_.network->isLost()) return;
  frame_.network->say(text);
  entry_->Clear();
}

void Company::write() {
  entry_->SetFocus();
  // Getting the focus selects everything, and the next key would delete it.
  entry_->SetInsertionPointEnd();
  entry_->CallAfter([entry = entry_] { entry->SetInsertionPointEnd(); });
}

int Company::selectedPlayer() const {
  const int i = players_->selected();
  return i >= 0 && i < static_cast<int>(ids_.size()) ? ids_[static_cast<std::size_t>(i)] : 0;
}

void Company::refreshPlayers() {
  const auto& client = *frame_.network;
  const int keep = selectedPlayer();
  ids_.clear();
  std::vector<std::vector<TableCell>> rows;
  int at = -1;
  const auto& finished = client.turn.finished;
  for (const auto& p : client.room.players) {
    if (p.id == keep) at = static_cast<int>(rows.size());
    ids_.push_back(p.id);
    std::string state;
    wxColour ink = colour::ink;
    const bool playing = client.session != nullptr, known = playing && p.country != 0;
    if (known && !client.session->state.country(p.country).alive) state = tr("player.fallen"), ink = colour::bad;
    else if (!p.connected) state = tr("player.absent"), ink = colour::bad;
    else if (playing) {
      const bool done = std::find(finished.begin(), finished.end(), p.id) != finished.end();
      state = tr(done ? "player.finished" : "player.thinking"), ink = done ? colour::good : colour::ink;
    } else if (p.id == client.room.host) state = tr("player.host");
    else state = tr(p.ready ? "player.ready" : "player.not.ready"), ink = p.ready ? colour::good : colour::quiet;
    std::vector<TableCell> row{{p.name + (playing && p.id == client.room.host ? " (" + tr("player.host") + ")" : ""), colour::ink, p.id == client.me},
                               {known ? countryName(client.session->state, p.country) : playing ? "?" : "", known ? colour::ink : colour::quiet}, {}, {state, ink}};
    if (known) row[2].swatch = countryColour(p.country);
    rows.push_back(std::move(row));
  }
  players_->setRows(std::move(rows));
  if (at >= 0) players_->select(at);
}

void Company::refreshChat() {
  std::vector<Line> lines;
  for (const auto& c : frame_.network->chat) lines.push_back({c.sender + ": " + c.text, c.player == frame_.network->me ? Tone::Info : Tone::Plain, c.player != frame_.network->me});
  chat_->setLines(lines);
  chat_->SetInsertionPointEnd();
  chat_->ShowPosition(chat_->GetLastPosition());
}

wxWindow* makeConnectPage(MainFrame& frame, const std::string& note) { return new ConnectPage(frame, note); }
wxWindow* makeLobbyPage(MainFrame& frame) { return new LobbyPage(frame); }
wxWindow* makeRoomOptionsPage(MainFrame& frame, bool newRoom) { return new RoomOptionsPage(frame, newRoom); }
wxWindow* makeWaitingPage(MainFrame& frame) { return new WaitingPage(frame); }

}  // namespace general::ui

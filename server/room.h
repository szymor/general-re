#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "ai/script_host.h"
#include "net/connection.h"
#include "net/messages.h"
#include "server/config.h"

namespace general::server {

using net::Clock;
using net::Reason;
using Link = std::shared_ptr<net::Connection>;

// What rooms need from the server.
class House {
public:
  virtual ~House() = default;
  virtual const Config& config() const = 0;
  virtual const ScriptLibrary& library() const = 0;
  // Runs `work` in a worker thread and then `done` in the server's.
  virtual void compute(std::function<void()> work, std::function<void()> done) = 0;
};

// Creates the world for a new game and picks the players' countries at random, as the
// original does. Conditions that cannot be met are dropped.
net::World prepareGame(const net::RoomOptions& options, int players, std::uint32_t seed, std::vector<int>& countries);

// A game with its players, from the waiting room to the result.
class Room : public std::enable_shared_from_this<Room> {
public:
  struct Player {
    int id = 0;
    std::string name;
    int country = 0;
    std::string tokenHash;
    Link link;  // empty while the player is absent
    bool ready = false, finished = false;
    bool missed = false;  // absent since an earlier year; nobody waits any more
    std::uint32_t lastOrder = 0;
    Clock::time_point lostAt{};
  };

  Room(House& house, std::uint32_t id, net::RoomOptions options, std::string passwordHash, std::string address);

  std::uint32_t id() const { return id_; }
  const std::string& address() const { return address_; }  // of its creator, "" after a restart
  const std::string& passwordHash() const { return passwordHash_; }
  net::RoomInfo info() const;
  bool isClosed() const { return closed_; }
  const std::vector<Player>& players() const { return players_; }
  const net::World& world() const { return world_; }
  net::Phase phase() const { return phase_; }

  // Each returns why it was refused, or nothing. `player` receives the new player's id.
  std::optional<Reason> join(const Link& link, const std::string& nickname, int& player);
  std::optional<Reason> rejoin(const Link& link, const std::string& token, int& player);
  std::optional<Reason> setOptions(int player, const net::RoomOptions& options);
  std::optional<Reason> start(int player);
  std::optional<Reason> remove(int player, int other);
  std::optional<Reason> setTurnLength(int player, int minutes);
  std::optional<Reason> endGame(int player);
  void ready(int player, bool ready);
  void leave(int player);
  void lost(int player, const Link& link);  // unless the player already has another one
  void orders(int player, net::Orders orders);
  void endTurn(int player, int year, bool finished);
  void pass(int player, int year);
  void chat(int player, const std::string& text);
  void sendView(int player);
  void tick();
  void close(Reason reason);

  // Everything needed to continue after a restart. Empty unless a game is running.
  std::string save() const;
  static std::shared_ptr<Room> load(House& house, const std::string& data);  // throws
  std::string fileName() const;
  void write() const;  // to the data folder
  void erase() const;

private:
  Player* find(int player);
  Player* playing(int player);  // whose country still exists
  bool isHost(int player) const { return player == host_; }
  void drop(int player);
  void toAll(const std::string& frame);
  bool showsCountries() const { return options_.showCountries || phase_ == net::Phase::Over; }
  void sendState();
  void sendTurn();
  void sendTo(Player& player);  // the view, and the result if the game is over
  std::string joined(Player& player);
  // Now, or when the worker has given the world back.
  void whenFree(std::function<void()> action);
  void work(std::function<void(net::World&)> job, std::function<void()> then);
  void beginYear();
  void check();
  void process();
  void finishGame();
  int secondsLeft() const;

  House& house_;
  std::uint32_t id_;
  net::RoomOptions options_;
  std::string passwordHash_, address_;
  net::Phase phase_ = net::Phase::Waiting;
  std::vector<Player> players_;
  int host_ = 0, nextPlayer_ = 1;
  net::World world_;
  bool busy_ = false, starting_ = false, processing_ = false, stopped_ = false, closed_ = false;
  std::vector<std::function<void()>> waiting_;
  std::optional<Clock::time_point> deadline_, pausedAt_;
  Clock::time_point emptySince_ = Clock::now();
  std::int64_t lastSeen_ = 0;  // seconds since 1970; somebody was connected
};

}  // namespace general::server

#pragma once
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "client/core/session.h"
#include "net/connection.h"
#include "net/messages.h"

namespace general {

// What a player needs to come back to a game: kept in the settings.
struct Ticket {
  std::string address;  // as Address::text()
  std::uint32_t room = 0;
  std::string token;

  std::string text() const;
  static std::optional<Ticket> parse(const std::string& text);
};

// The connection to a server and everything it has told us. The connection lives in a
// thread of its own; all the rest happens inside process() and the other functions, which
// must be called from one thread.
class NetworkClient {
public:
  enum class Stage {
    Offline,
    Connecting,
    Lobby,
    Waiting,  // for the game to start
    Playing,
    Over,
  };
  enum class Change {
    Connected,
    UnknownServer,  // its fingerprint is not known yet; remember it. Followed by Connected.
    WrongServer,    // its fingerprint has changed. The connection has been closed.
    Failed,         // could not connect; see `error`
    Rooms,
    Entered,    // a room
    Room,       // players or options
    NewYear,    // or the first view of a game
    Corrected,  // the server had a different opinion about the player's own country
    Turn,
    Chat,
    GameOver,
    Refused,  // see `refusal`
    Lost,     // the connection; it is being restored
    Restored,
    Left,  // the server; see `reason`
  };

  // `wake` is called from another thread when process() has something to do.
  explicit NetworkClient(std::function<void()> wake = [] {});
  ~NetworkClient();
  std::function<void(Change)> onChange = [](Change) {};
  net::ConnectionLimits limits;

  // Call often, ten times a second or more. Handles what has arrived and sends orders.
  void process();

  // The fingerprint may be empty if it is not known.
  void connect(const net::Address& address, const std::string& fingerprint);
  void resume(const Ticket& ticket, const std::string& fingerprint);
  void disconnect();  // the country waits for the player's return
  void listRooms();
  void createRoom(const std::string& nickname, const net::RoomOptions& options, const std::string& password);
  void join(std::uint32_t room, const std::string& nickname, const std::string& password);
  void leaveRoom();
  void setReady(bool ready);
  void setOptions(const net::RoomOptions& options);
  void start();
  void removePlayer(int player);
  void setTurnLength(int minutes);
  void endGame();
  void say(const std::string& text);
  void endTurn(bool finished);
  void pass();

  Stage stage() const { return stage_; }
  bool isLost() const { return lost_; }  // and being restored
  bool isHost() const { return room.host != 0 && room.host == me; }
  bool hasFinished() const;
  int secondsLeft() const;
  const net::Address& address() const { return address_; }
  const std::optional<Ticket>& ticket() const { return ticket_; }
  const net::PlayerInfo* player(int id) const;

  net::Welcome welcome;
  std::string serverFingerprint, error;
  net::Refused refusal;
  net::Reason reason = net::Reason::Internal;
  std::vector<net::RoomInfo> rooms;
  net::RoomState room;
  int me = 0;
  net::TurnState turn;
  std::vector<net::ChatLine> chat;
  bool stopped = false;              // the host ended the game
  std::shared_ptr<Session> session;  // from the first view on

  int corrections = 0;  // for tests

private:
  class Line;
  struct Pending {
    std::uint32_t number;
    Command command;
    bool sent;
  };
  struct Batch {
    int year;
    std::uint32_t last;
    std::optional<std::uint32_t> checksum;
  };

  void dial();
  void opened(const std::string& fingerprint);
  void received(net::Kind kind, const std::string& content);
  void closed(const std::string& why);
  void showView(net::View view);
  void record(const Command& command);
  void flush();
  void leaveServer(net::Reason why);
  void forgetRoom();
  template <class M> void send(const M& message);

  std::function<void()> wake_;
  std::shared_ptr<Line> line_;
  Stage stage_ = Stage::Offline;
  net::Address address_;
  std::string expected_;
  std::optional<Ticket> ticket_;
  bool lost_ = false, greeted_ = false, viewAsked_ = false;
  int failures_ = 0;
  net::Clock::time_point retryAt_, turnAt_, flushedAt_;
  std::deque<Pending> pending_;
  std::deque<Batch> batches_;
  std::uint32_t next_ = 1;
};

}  // namespace general

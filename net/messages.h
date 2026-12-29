#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "engine/orders.h"
#include "engine/state.h"
#include "net/view.h"

// The messages of docs/network.md, section 5.
namespace general::net {

inline constexpr int kProtocolVersion = 3;
inline constexpr std::uint16_t kDefaultPort = 24545;
inline constexpr std::size_t kLargestFromClient = 4 * 1024, kLargestFromServer = 256 * 1024;
inline constexpr std::size_t kLongestNickname = 60, kLongestRoomName = 80, kLongestPassword = 100, kLongestScript = 60, kLongestChat = 1200;  // bytes
inline constexpr int kChatLetters = 300, kNicknameLetters = 20;
inline constexpr int kMostCommands = 64, kMostRooms = 1000, kMostMinutes = 60, kMostScripts = 50;
inline constexpr int kTokenBytes = 16;

enum class Kind : std::uint8_t {
  Hello = 1, ListRooms, CreateRoom, JoinRoom, Rejoin, LeaveRoom, Ready, SetOptions, StartGame, RemovePlayer, SetTurnLength, EndGame,
  Orders, EndTurn, Pass, Chat, RequestView,
  Ping = 32, Pong,
  Welcome = 64, Refused, RoomList, Joined, RoomState, View, OrdersDone, TurnState, ChatLine, GameOver, Closing,
};

enum class Reason : std::uint8_t {
  WrongVersion, NoSuchRoom, RoomFull, WrongPassword, NameTaken, BadName, AlreadyStarted, TooManyRooms, TooFast, TooManyAttempts,
  NotAllowed, BadOptions, NotReady, UnknownToken, Internal,
  // Only in Closing:
  Restart, Removed, RoomClosed, Replaced, Protocol, TooManyConnections, Silent,
};
inline constexpr int kReasons = 22;

enum class Phase : std::uint8_t { Waiting, Playing, Over };

struct RoomOptions {
  std::string name;
  int players = 4;  // most
  int width = 100;
  bool round = true;  // see Map::round
  int countries = 10;
  bool randomCount = false, notNeighbours = true, notInCorner = false, threeNeighbours = false;
  int minutes = 5;  // for a turn, 0: no limit
  std::string script = "advanced";
  bool dieAfterMove = true, populationToWinner = false;
  bool showCountries = false;  // who plays which, from the start

  bool valid() const;
  bool operator==(const RoomOptions&) const = default;
};

// --- From the client ---

struct Hello { static constexpr Kind kind = Kind::Hello; int version = kProtocolVersion; std::string program; };
struct ListRooms { static constexpr Kind kind = Kind::ListRooms; };
struct CreateRoom { static constexpr Kind kind = Kind::CreateRoom; std::string nickname, password; RoomOptions options; };
struct JoinRoom { static constexpr Kind kind = Kind::JoinRoom; std::uint32_t room = 0; std::string nickname, password; };
struct Rejoin { static constexpr Kind kind = Kind::Rejoin; std::uint32_t room = 0; std::string token; };
struct LeaveRoom { static constexpr Kind kind = Kind::LeaveRoom; };
struct Ready { static constexpr Kind kind = Kind::Ready; bool ready = true; };
struct SetOptions { static constexpr Kind kind = Kind::SetOptions; RoomOptions options; };
struct StartGame { static constexpr Kind kind = Kind::StartGame; };
struct RemovePlayer { static constexpr Kind kind = Kind::RemovePlayer; int player = 0; };
struct SetTurnLength { static constexpr Kind kind = Kind::SetTurnLength; int minutes = 0; };
struct EndGame { static constexpr Kind kind = Kind::EndGame; };
struct Orders { static constexpr Kind kind = Kind::Orders; int year = 1; std::uint32_t first = 1; std::vector<Command> commands; };
struct EndTurn { static constexpr Kind kind = Kind::EndTurn; int year = 1; bool finished = true; };
struct Pass { static constexpr Kind kind = Kind::Pass; int year = 1; };
struct Chat { static constexpr Kind kind = Kind::Chat; std::string text; };
struct RequestView { static constexpr Kind kind = Kind::RequestView; };

// --- From the server ---

struct Welcome {
  static constexpr Kind kind = Kind::Welcome;
  int version = kProtocolVersion;
  std::string name, message;
  std::vector<std::string> scripts;  // the computer players a room may use
};
struct Refused { static constexpr Kind kind = Kind::Refused; Kind request = Kind::Hello; Reason reason = Reason::Internal; };
struct RoomInfo {
  std::uint32_t room = 0;
  std::string name;
  Phase phase = Phase::Waiting;
  bool password = false;
  int year = 1, players = 0, places = 0, width = 100, countries = 0, minutes = 0;
};
struct RoomList { static constexpr Kind kind = Kind::RoomList; std::vector<RoomInfo> rooms; };
struct Joined { static constexpr Kind kind = Kind::Joined; std::uint32_t room = 0; int player = 0; std::string token; };
struct PlayerInfo {
  int id = 0, country = 0;  // 0 also if it is secret
  std::string name;
  bool ready = false, connected = true;
};
struct RoomState {
  static constexpr Kind kind = Kind::RoomState;
  RoomOptions options;
  Phase phase = Phase::Waiting;
  int host = 0;
  std::vector<PlayerInfo> players;
};
struct OrdersDone { static constexpr Kind kind = Kind::OrdersDone; std::uint32_t last = 0, checksum = 0; };
struct TurnState {
  static constexpr Kind kind = Kind::TurnState;
  int year = 1;
  bool limited = false, paused = false, processing = false;
  int seconds = 0;  // left, if limited
  std::vector<int> finished;  // players
};
struct ChatLine { static constexpr Kind kind = Kind::ChatLine; int player = 0; std::string sender, text; };
struct GameOver {
  static constexpr Kind kind = Kind::GameOver;
  bool stopped = false;  // by the host
  GameState state;       // only names, results, history and the map
};
struct Closing { static constexpr Kind kind = Kind::Closing; Reason reason = Reason::Restart; };

// A complete frame: length, type and content.
std::string encode(Kind kind, const std::string& content);
template <class M> std::string encode(const M& message);
std::string encode(const View& view);
// Throws WireError if anything is wrong.
template <class M> M decode(std::string_view content);
View decodeView(std::string_view content);

class In;
class Out;
// The parts of a world beyond the game's own save format, for the server's files.
void saveYear(Out& out, const World& world);
void loadYear(In& in, World& world);

int letters(const std::string& text);  // of valid UTF-8

}  // namespace general::net

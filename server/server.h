#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "server/room.h"

namespace general::server {

// Accepts players and leads them to their rooms. Everything happens in the thread of the
// io_context, except for the work given to compute().
class Server : public House {
public:
  // Throws if the data folder or the port cannot be used.
  Server(asio::io_context& io, Config config, ScriptLibrary library);
  ~Server() override;

  std::uint16_t port() const { return port_; }
  const std::string& fingerprint() const { return fingerprint_; }
  // Saves all games and says goodbye. The io_context runs out of work soon after.
  void stop();

  const std::map<std::uint32_t, std::shared_ptr<Room>>& rooms() const { return rooms_; }
  std::size_t visitorCount() const { return visitors_.size(); }

  const Config& config() const override { return config_; }
  const ScriptLibrary& library() const override { return library_; }
  void compute(std::function<void()> work, std::function<void()> done) override;

private:
  struct Bucket {  // of messages: fills up with time
    double level;
    Clock::time_point last = Clock::now();
    bool take(double perSecond, double most);
  };
  struct Visitor {
    Link link;
    std::string address;
    bool greeted = false, joining = false;
    Clock::time_point since = Clock::now();
    std::shared_ptr<Room> room;
    int player = 0;
    Bucket messages, chat;
  };
  using Guest = std::shared_ptr<Visitor>;
  struct Attempts {
    int count = 0;
    Clock::time_point since = Clock::now();
  };

  void listen(asio::ip::tcp::acceptor& acceptor);
  void welcome(asio::ip::tcp::socket socket);
  void handle(const Guest& guest, net::Kind kind, std::string_view content);
  void create(const Guest& guest, const net::CreateRoom& request);
  void join(const Guest& guest, const net::JoinRoom& request);
  void rejoin(const Guest& guest, const net::Rejoin& request);
  void refuse(const Guest& guest, net::Kind request, Reason reason);
  void part(const Guest& guest, Reason reason);  // a last message, then the end
  bool mayTry(const std::string& address);
  std::shared_ptr<Room> findRoom(std::uint32_t id) const;
  void loadRooms();
  void tick();

  asio::io_context& io_;
  Config config_;
  ScriptLibrary library_;
  std::string fingerprint_;
  std::unique_ptr<asio::ssl::context> tls_;
  std::vector<asio::ip::tcp::acceptor> acceptors_;
  asio::steady_timer timer_;
  std::uint16_t port_ = 0;
  std::map<std::uint32_t, std::shared_ptr<Room>> rooms_;
  std::map<net::Connection*, Guest> visitors_;
  std::map<std::string, Attempts> attempts_;
  bool stopping_ = false;
  asio::thread_pool pool_;
};

// Connections are counted per IPv4 address or IPv6 /64 network, which one person controls.
std::string addressKey(const asio::ip::address& address);

}  // namespace general::server

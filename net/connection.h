#pragma once
#include <asio.hpp>
#include <asio/ssl.hpp>
#include <chrono>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "net/crypto.h"
#include "net/messages.h"

namespace general::net {

using Milliseconds = std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

struct ConnectionLimits {
  std::size_t largestIncoming = kLargestFromServer;
  std::size_t mostUnsent = 1024 * 1024;  // bytes
  Milliseconds handshake{10'000}, ping{20'000}, silence{60'000};
};

asio::ssl::context serverContext(const Identity& identity);
asio::ssl::context clientContext();

// One encrypted connection that carries messages. Used by both sides, from the thread of
// its io_context only. Answers pings, and closes itself when the other side is silent.
class Connection : public std::enable_shared_from_this<Connection> {
public:
  Connection(asio::ip::tcp::socket socket, asio::ssl::context& context, const ConnectionLimits& limits);

  std::function<void()> onOpen;
  std::function<void(Kind, std::string_view)> onMessage;
  // Called once, after which nothing else is called.
  std::function<void(const std::string& why)> onClosed;

  void start(asio::ssl::stream_base::handshake_type side);
  void send(std::string frame);
  // Closes after everything has been sent.
  void finish();
  void close(const std::string& why);
  bool isOpen() const { return open_ && !closing_; }
  std::string fingerprint() { return peerFingerprint(stream_.native_handle()); }

private:
  void readHeader();
  void readBody(std::size_t size);
  void write();
  void drain();
  void watch();
  asio::ssl::stream<asio::ip::tcp::socket> stream_;
  asio::steady_timer timer_;
  ConnectionLimits limits_;
  std::array<unsigned char, 4> header_{};
  std::string body_;
  std::deque<std::string> queue_;
  std::size_t unsent_ = 0;
  Clock::time_point started_, heard_, sent_, finishing_;
  bool open_ = false, closing_ = false, closed_ = false, writing_ = false;
};

// "name", "name:port", "1.2.3.4:port", "[2001:db8::1]:port", each with "#fingerprint" or not.
struct Address {
  std::string host;
  std::uint16_t port = kDefaultPort;
  std::string fingerprint;

  static bool parse(const std::string& text, Address& address);
  std::string text() const;  // without the fingerprint and the usual port
  // Whether this leads to `server`, whose fingerprint is known, and names no other one.
  bool leadsTo(const Address& server) const;
};

// Tries all addresses of a host, IPv6 first and the next one after a quarter of a second,
// and keeps the first that answers.
class Dialer : public std::enable_shared_from_this<Dialer> {
public:
  using Done = std::function<void(std::string error, asio::ip::tcp::socket socket)>;
  Dialer(asio::io_context& io, Done done);
  void start(const Address& address, Milliseconds limit = Milliseconds(15'000));
  void cancel();

private:
  void next();
  void finish(const std::string& error, asio::ip::tcp::socket socket);
  asio::io_context& io_;
  asio::ip::tcp::resolver resolver_;
  asio::steady_timer pause_, limit_;
  std::vector<asio::ip::tcp::endpoint> endpoints_;
  std::vector<std::shared_ptr<asio::ip::tcp::socket>> attempts_;
  std::size_t failed_ = 0;
  std::string error_;
  Done done_;
};

}  // namespace general::net

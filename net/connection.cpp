#include "net/connection.h"

#include <algorithm>
#include <charconv>
#include <utility>

namespace general::net {

using asio::ip::tcp;
using Failure = std::error_code;

asio::ssl::context serverContext(const Identity& identity) {
  asio::ssl::context context(asio::ssl::context::tls_server);
  SSL_CTX_set_min_proto_version(context.native_handle(), TLS1_3_VERSION);
  // Sessions are never resumed, so there is nothing to remember about clients.
  SSL_CTX_set_num_tickets(context.native_handle(), 0);
  SSL_CTX_set_session_cache_mode(context.native_handle(), SSL_SESS_CACHE_OFF);
  useIdentity(context.native_handle(), identity);
  return context;
}

asio::ssl::context clientContext() {
  asio::ssl::context context(asio::ssl::context::tls_client);
  SSL_CTX_set_min_proto_version(context.native_handle(), TLS1_3_VERSION);
  // No authority vouches for the certificate. The client compares its fingerprint, before
  // it sends anything.
  context.set_verify_mode(asio::ssl::verify_none);
  return context;
}

Connection::Connection(tcp::socket socket, asio::ssl::context& context, const ConnectionLimits& limits)
    : stream_(std::move(socket), context), timer_(stream_.get_executor()), limits_(limits) {}

void Connection::start(asio::ssl::stream_base::handshake_type side) {
  Failure ignored;
  stream_.next_layer().set_option(tcp::no_delay(true), ignored);
  started_ = heard_ = sent_ = Clock::now();
  watch();
  stream_.async_handshake(side, [self = shared_from_this()](Failure e) {
    if (self->closed_) return;
    if (e) return self->close(e.message());
    self->open_ = true;
    self->heard_ = Clock::now();
    if (self->onOpen) self->onOpen();
    if (self->closed_) return;
    self->readHeader();
    self->write();
  });
}

void Connection::send(std::string frame) {
  if (closed_ || closing_) return;
  unsent_ += frame.size();
  if (unsent_ > limits_.mostUnsent) return close("the other side is too slow");
  queue_.push_back(std::move(frame));
  write();
}

void Connection::write() {
  if (!open_ || closed_ || writing_) return;
  if (queue_.empty()) {
    if (closing_) drain();
    return;
  }
  writing_ = true;
  asio::async_write(stream_, asio::buffer(queue_.front()), [self = shared_from_this()](Failure e, std::size_t) {
    self->writing_ = false;
    if (self->closed_) return;
    if (e) return self->close(e.message());
    self->sent_ = Clock::now();
    self->unsent_ -= self->queue_.front().size();
    self->queue_.pop_front();
    self->write();
  });
}

void Connection::finish() {
  if (closed_ || closing_) return;
  closing_ = true;
  finishing_ = Clock::now();
  if (!open_) return close("closed");
  write();
}

// Ends sending, then waits for the other side to do the same. Closing at once could make
// the system throw away the last message on its way.
void Connection::drain() {
  Failure ignored;
  stream_.next_layer().shutdown(tcp::socket::shutdown_send, ignored);
}

void Connection::close(const std::string& why) {
  if (closed_) return;
  closed_ = true;
  Failure ignored;
  timer_.cancel();
  stream_.next_layer().close(ignored);
  // The callbacks may own whoever called this, so they live until it returns.
  auto closed = std::move(onClosed);
  asio::post(stream_.get_executor(), [self = shared_from_this(), closed = std::move(closed), why] {
    self->onOpen = {};
    self->onMessage = {};
    if (closed) closed(why);
  });
}

void Connection::readHeader() {
  asio::async_read(stream_, asio::buffer(header_), [self = shared_from_this()](Failure e, std::size_t) {
    if (self->closed_) return;
    if (e) return self->close(e == asio::error::eof || e == asio::ssl::error::stream_truncated ? "closed" : e.message());
    std::size_t size = 0;
    for (std::size_t i = 0; i < 4; ++i) size |= static_cast<std::size_t>(self->header_[i]) << (8 * i);
    if (size < 1 || size > self->limits_.largestIncoming) return self->close("a message has a wrong size");
    self->readBody(size);
  });
}

void Connection::readBody(std::size_t size) {
  body_.resize(size);
  asio::async_read(stream_, asio::buffer(body_), [self = shared_from_this()](Failure e, std::size_t) {
    if (self->closed_) return;
    if (e) return self->close(e.message());
    self->heard_ = Clock::now();
    const auto kind = static_cast<Kind>(static_cast<unsigned char>(self->body_[0]));
    if (kind == Kind::Ping || kind == Kind::Pong) {
      if (self->body_.size() != 1) return self->close("a message has a wrong size");
      // Never more than one answer waiting, or a flood of pings would fill the queue.
      if (kind == Kind::Ping && self->queue_.empty()) self->send(encode(Kind::Pong, {}));
    } else if (!self->closing_ && self->onMessage) {
      self->onMessage(kind, std::string_view(self->body_).substr(1));
    }
    if (!self->closed_) self->readHeader();
  });
}

void Connection::watch() {
  const auto shortest = std::min({limits_.handshake, limits_.ping, limits_.silence});
  timer_.expires_after(std::clamp(shortest / 4, Milliseconds(5), Milliseconds(1000)));
  timer_.async_wait([self = shared_from_this()](Failure e) {
    if (e || self->closed_) return;
    const auto now = Clock::now();
    if (!self->open_ && now - self->started_ > self->limits_.handshake) return self->close("no answer");
    if (self->closing_ && now - self->finishing_ > Milliseconds(2000)) return self->close("closed");
    if (self->open_ && now - self->heard_ > self->limits_.silence) return self->close("no answer");
    if (self->open_ && !self->closing_ && now - std::min(self->heard_, self->sent_) > self->limits_.ping && self->queue_.empty())
      self->send(encode(Kind::Ping, {}));
    if (!self->closed_) self->watch();
  });
}

bool Address::parse(const std::string& input, Address& result) {
  Address a;
  std::string text = input;
  text.erase(0, text.find_first_not_of(" \t"));
  text.erase(text.find_last_not_of(" \t") + 1);
  if (const auto hash = text.find('#'); hash != std::string::npos) {
    a.fingerprint = text.substr(hash + 1);
    if (!isFingerprint(a.fingerprint)) return false;
    text.resize(hash);
  }
  std::string port;
  if (!text.empty() && text[0] == '[') {
    const auto end = text.find(']');
    if (end == std::string::npos) return false;
    a.host = text.substr(1, end - 1);
    const auto rest = text.substr(end + 1);
    if (!rest.empty() && (rest[0] != ':' || rest.size() == 1)) return false;
    if (!rest.empty()) port = rest.substr(1);
  } else if (std::count(text.begin(), text.end(), ':') == 1) {
    const auto colon = text.find(':');
    a.host = text.substr(0, colon);
    port = text.substr(colon + 1);
    if (port.empty()) return false;
  } else {
    a.host = text;  // a name, or an IPv6 address without brackets
  }
  if (a.host.empty() || a.host.size() > 253) return false;
  for (unsigned char c : a.host)
    if (c <= ' ' || c == 0x7f || c == '/' || c == '@' || c == '[' || c == ']') return false;
  if (!port.empty()) {
    const auto [end, error] = std::from_chars(port.data(), port.data() + port.size(), a.port);
    if (error != std::errc() || end != port.data() + port.size() || a.port == 0) return false;
  }
  result = a;
  return true;
}

std::string Address::text() const {
  const bool brackets = host.find(':') != std::string::npos;
  return (brackets ? "[" + host + "]" : host) + (port == kDefaultPort ? "" : ":" + std::to_string(port));
}

bool Address::leadsTo(const Address& server) const {
  const auto plain = [](std::string name) {
    if (name.ends_with('.')) name.pop_back();
    for (char& c : name)
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return name;
  };
  return port == server.port && plain(host) == plain(server.host) && (fingerprint.empty() || fingerprint == server.fingerprint);
}

Dialer::Dialer(asio::io_context& io, Done done) : io_(io), resolver_(io), pause_(io), limit_(io), done_(std::move(done)) {}

void Dialer::start(const Address& address, Milliseconds limit) {
  limit_.expires_after(limit);
  limit_.async_wait([self = shared_from_this()](Failure e) {
    if (!e) self->finish("no answer", tcp::socket(self->io_));
  });
  resolver_.async_resolve(address.host, std::to_string(address.port), [self = shared_from_this()](Failure e, const tcp::resolver::results_type& found) {
    if (!self->done_) return;
    if (e) return self->finish(e.message(), tcp::socket(self->io_));
    std::vector<tcp::endpoint> six, four;
    for (const auto& entry : found) (entry.endpoint().address().is_v6() ? six : four).push_back(entry.endpoint());
    // Alternately, so that a broken IPv6 with many addresses does not hold up IPv4.
    for (std::size_t i = 0; i < std::max(six.size(), four.size()); ++i) {
      if (i < six.size()) self->endpoints_.push_back(six[i]);
      if (i < four.size()) self->endpoints_.push_back(four[i]);
    }
    self->next();
  });
}

void Dialer::next() {
  if (!done_ || attempts_.size() == endpoints_.size()) return;
  const auto endpoint = endpoints_[attempts_.size()];
  auto socket = std::make_shared<tcp::socket>(io_);
  attempts_.push_back(socket);
  socket->async_connect(endpoint, [self = shared_from_this(), socket](Failure e) {
    if (!self->done_) return;
    if (!e) return self->finish({}, std::move(*socket));
    self->error_ = e.message();
    if (++self->failed_ == self->endpoints_.size()) return self->finish(self->error_, tcp::socket(self->io_));
    if (self->failed_ == self->attempts_.size()) self->next();
  });
  pause_.expires_after(Milliseconds(250));
  pause_.async_wait([self = shared_from_this()](Failure e) {
    if (!e) self->next();
  });
}

void Dialer::cancel() {
  if (!done_) return;
  done_ = {};
  finish({}, tcp::socket(io_));
}

void Dialer::finish(const std::string& error, tcp::socket socket) {
  auto done = std::exchange(done_, {});
  Failure ignored;
  resolver_.cancel();
  pause_.cancel();
  limit_.cancel();
  for (auto& s : attempts_) s->close(ignored);
  if (done) done(error, std::move(socket));
}

}  // namespace general::net

#include <algorithm>
#include <charconv>
#include <csignal>
#include <ctime>
#include <iostream>
#include <string>

#include "commit.h"
#include "net/wire.h"
#include "server/server.h"

namespace {

const char* const kUsage = R"(Usage: general-server --data FOLDER [options]

  --data FOLDER          where games and the server's key are kept (required)
  --port N               port to listen on, IPv4 and IPv6 (24545)
  --name TEXT            the server's name
  --message TEXT         shown to players who connect
  --scripts FOLDER       more computer players, *.lua
  --rooms N              most games at the same time (100)
  --rooms-per-address N  (3)
  --connections N        (500)
  --connections-per-address N  (10)
  --workers N            threads that process years (2)
  --script-seconds N     longest turn of a computer player (2)
  --quiet                log nothing but errors
  --version
  --help

An address counts as one IPv4 address or one IPv6 /64 network.
)";

struct UsageError {
  std::string text;
};

int whole(const std::string& option, const std::string& text, int low, int high) {
  int n = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), n);
  if (error != std::errc() || end != text.data() + text.size() || n < low || n > high)
    throw UsageError{option + " needs a number from " + std::to_string(low) + " to " + std::to_string(high)};
  return n;
}

void writeLog(const std::string& line) {
  const std::time_t now = std::time(nullptr);
  char stamp[32];
  std::strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%SZ ", std::gmtime(&now));
  std::clog << stamp << line << std::endl;
}

}  // namespace

int main(int argc, char** argv) {
  using namespace general;
  server::Config config;
  std::string scripts;
  bool quiet = false;
  try {
    for (int i = 1; i < argc; ++i) {
      const std::string option = argv[i];
      if (option == "--help") return std::cout << kUsage, 0;
      if (option == "--version") return std::cout << "general-server " GENERAL_COMMIT ", protocol " << net::kProtocolVersion << "\n", 0;
      if (option == "--quiet") {
        quiet = true;
        continue;
      }
      if (i + 1 == argc) throw UsageError{option + " is unknown or needs a value"};
      const std::string value = argv[++i];
      if (option == "--data") config.dataFolder = value;
      else if (option == "--port") config.port = static_cast<std::uint16_t>(whole(option, value, 1, 65535));
      else if (option == "--name") config.name = value;
      else if (option == "--message") config.message = value;
      else if (option == "--scripts") scripts = value;
      else if (option == "--rooms") config.rooms = whole(option, value, 1, net::kMostRooms);
      else if (option == "--rooms-per-address") config.roomsPerAddress = whole(option, value, 1, net::kMostRooms);
      else if (option == "--connections") config.connections = whole(option, value, 1, 100000);
      else if (option == "--connections-per-address") config.connectionsPerAddress = whole(option, value, 1, 100000);
      else if (option == "--workers") config.workers = whole(option, value, 1, 64);
      else if (option == "--script-seconds") config.scriptSeconds = whole(option, value, 1, 60);
      else throw UsageError{option + " is unknown"};
    }
    if (config.dataFolder.empty()) throw UsageError{"--data is missing"};
    if (!net::isCleanText(config.name) || config.name.size() > 100) throw UsageError{"--name needs up to 100 bytes of UTF-8 in one line"};
    if (!net::isCleanText(config.message) || config.message.size() > 1000) throw UsageError{"--message needs up to 1000 bytes of UTF-8 in one line"};
  } catch (const UsageError& e) {
    std::cerr << e.text << "\n\n" << kUsage;
    return 2;
  }
  if (!quiet) config.log = writeLog;
  try {
    ScriptLibrary library;
    if (!scripts.empty()) library.addFolder(scripts);
    for (const auto& name : library.players())
      if (!net::isCleanText(name) || name.size() > net::kLongestScript) throw std::runtime_error("a computer player's name is not usable: " + name);
    asio::io_context io;
    server::Server server(io, config, library);
    asio::signal_set signals(io, SIGINT, SIGTERM);
    signals.async_wait([&](std::error_code, int) {
      if (!quiet) writeLog("stopping");
      server.stop();
    });
    if (!quiet) {
      writeLog("listening on port " + std::to_string(server.port()));
      writeLog("fingerprint " + server.fingerprint());
      writeLog("players connect to HOST:" + std::to_string(server.port()) + "#" + server.fingerprint());
    }
    io.run();
    return 0;
  } catch (const std::exception& e) {
    writeLog(std::string("error: ") + e.what());
    return 1;
  }
}

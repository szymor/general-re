#pragma once
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>

#include "net/connection.h"

namespace general::server {

using net::Milliseconds;

// What the operator can choose. Tests also shorten the times.
struct Config {
  std::string dataFolder;
  std::uint16_t port = net::kDefaultPort;  // 0: any free one
  std::string name = "The General", message;

  int connections = 500, connectionsPerAddress = 10;
  int rooms = 100, roomsPerAddress = 3;
  int messagesPerSecond = 50, messageBurst = 200;
  int chatLines = 5;         // in chatTime
  int attemptsPerMinute = 5;  // wrong passwords and tokens
  int workers = 2;            // threads that process years
  double scriptSeconds = 2;   // for one computer player's turn

  net::ConnectionLimits connection{net::kLargestFromClient, 1024 * 1024, Milliseconds(10'000), Milliseconds(20'000), Milliseconds(60'000)};
  Milliseconds chatTime{10'000};
  Milliseconds grace{120'000};         // the others wait this long for somebody who is lost
  Milliseconds hostAbsence{300'000};   // then somebody else becomes host
  Milliseconds emptyRoom{3'600'000};   // a finished game without players is removed
  std::chrono::seconds abandoned{14 * 24 * 3600};  // so is a running one
  Milliseconds minute{60'000};         // of turn length
  Milliseconds tick{250};
  std::function<void(const std::string&)> log = [](const std::string&) {};
};

}  // namespace general::server

#pragma once
#include <map>
#include <string>
#include <vector>

#include "engine/game.h"

namespace general {

// The Hall of Fame: the ten best victories on this computer.
struct Record {
  std::string name;
  int score = 0, countries = 0, destroyed = 0, year = 0, levels = 0, saves = 0;
  Difficulty difficulty = Difficulty::Normal;
};

class HallOfFame {
public:
  static constexpr std::size_t kLongest = 10;
  explicit HallOfFame(std::string path);
  const std::vector<Record>& records() const { return records_; }
  // Adds a victory; its place from 0, or -1 if it is not good enough or not a win.
  int add(const GameState& state);
  void clear();

private:
  void write() const;
  std::string path_;
  std::vector<Record> records_;
};

// Small settings file: "key = value" lines.
class Settings {
public:
  explicit Settings(std::string path);
  std::string text(const std::string& key, const std::string& other) const;
  bool flag(const std::string& key, bool other) const { return text(key, other ? "1" : "0") == "1"; }
  int number(const std::string& key, int other) const;
  void set(const std::string& key, const std::string& value);
  void set(const std::string& key, const char* value) { set(key, std::string(value)); }
  void set(const std::string& key, bool value) { set(key, std::string(value ? "1" : "0")); }
  void set(const std::string& key, int value) { set(key, std::to_string(value)); }
  bool write() const;

private:
  std::string path_;
  std::map<std::string, std::string> values_;
};

}  // namespace general

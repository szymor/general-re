#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace general {

// Texts of the current language. Missing ones fall back to English, then to the key itself.
class Texts {
public:
  static Texts& get();
  void use(const std::string& language);  // one of languages()
  const std::string& language() const { return language_; }
  bool has(const std::string& key) const;
  const std::string& find(const std::string& key) const;

  static const std::vector<std::string>& languages();
  static std::map<std::string, std::string> parse(const std::string& source);
  static std::map<std::string, std::string> all(const std::string& language);

private:
  Texts();
  std::string language_;
  std::map<std::string, std::string> english_, current_;
};

std::string fillIn(std::string_view pattern, const std::vector<std::string>& values);

inline std::string toText(const std::string& s) { return s; }
inline std::string toText(const char* s) { return s; }
inline std::string toText(int n) { return std::to_string(n); }

// The text for a key, with {0}, {1}... replaced.
template <class... Args>
std::string tr(const std::string& key, const Args&... args) {
  return fillIn(Texts::get().find(key), {toText(args)...});
}

}  // namespace general

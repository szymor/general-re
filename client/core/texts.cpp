#include "client/core/texts.h"

namespace general {

std::map<std::string, std::string> embeddedTexts();

Texts& Texts::get() {
  static Texts texts;
  return texts;
}

Texts::Texts() : language_("en"), english_(all("en")), current_(english_) {}

const std::vector<std::string>& Texts::languages() {
  static const std::vector<std::string> list{"en", "cs", "de", "es", "fr", "it",
                                             "pl", "pt", "ru", "tr", "uk"};
  return list;
}

void Texts::use(const std::string& language) {
  for (const auto& known : languages())
    if (known == language) {
      language_ = language;
      current_ = all(language);
    }
}

bool Texts::has(const std::string& key) const { return current_.count(key) != 0 || english_.count(key) != 0; }

const std::string& Texts::find(const std::string& key) const {
  if (const auto it = current_.find(key); it != current_.end()) return it->second;
  if (const auto it = english_.find(key); it != english_.end()) return it->second;
  return key;
}

// "key = text" on each line; \n in a text starts a new line, # starts a comment line.
std::map<std::string, std::string> Texts::parse(const std::string& source) {
  std::map<std::string, std::string> result;
  for (std::size_t at = 0; at < source.size();) {
    const auto end = std::min(source.find('\n', at), source.size());
    std::string line = source.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const auto equals = line.find(" = ");
    if (line.empty() || line[0] == '#' || equals == std::string::npos) continue;
    std::string text;
    for (std::size_t i = equals + 3; i < line.size(); ++i) {
      if (line[i] == '\\' && i + 1 < line.size()) {
        ++i;
        text += line[i] == 'n' ? '\n' : line[i];
      } else {
        text += line[i];
      }
    }
    result[line.substr(0, equals)] = text;
  }
  return result;
}

std::map<std::string, std::string> Texts::all(const std::string& language) {
  std::map<std::string, std::string> result;
  for (const auto& [name, source] : embeddedTexts())
    if (name.size() > 3 && name.substr(name.size() - 3) == "_" + language) result.merge(parse(source));
  return result;
}

std::string fillIn(std::string_view pattern, const std::vector<std::string>& values) {
  std::string result;
  for (std::size_t i = 0; i < pattern.size(); ++i) {
    if (pattern[i] == '{' && i + 2 < pattern.size() && pattern[i + 2] == '}' && pattern[i + 1] >= '0' &&
        static_cast<std::size_t>(pattern[i + 1] - '0') < values.size()) {
      result += values[static_cast<std::size_t>(pattern[i + 1] - '0')];
      i += 2;
    } else {
      result += pattern[i];
    }
  }
  return result;
}

}  // namespace general

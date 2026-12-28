#pragma once
#include <wx/timer.h>

#include <memory>
#include <string>
#include <vector>

namespace general::ui {

// Plays files one after another and starts over at the end. Without a sound device, or if the
// game was built without SDL3_mixer, it does nothing.
class Music {
public:
  explicit Music(std::vector<std::string> files);
  ~Music();
  static bool available();  // whether the game was built with sound
  void set(bool on, int volume);  // volume 0 to 100

private:
  void next();
  struct Player;
  std::unique_ptr<Player> player_;  // while the music is on
  std::vector<std::string> files_;
  std::size_t at_ = 0;
  wxTimer timer_;
};

}  // namespace general::ui

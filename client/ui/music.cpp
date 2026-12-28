#include "client/ui/music.h"

#ifdef GENERAL_HAS_SOUND
#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>
#endif

namespace general::ui {

#ifdef GENERAL_HAS_SOUND

struct Music::Player {
  MIX_Mixer* mixer = nullptr;
  MIX_Track* track = nullptr;
  MIX_Audio* audio = nullptr;

  Player() {
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    SDL_SetHint(SDL_HINT_APP_NAME, "General");
    if (!MIX_Init()) return;
    mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (mixer != nullptr) track = MIX_CreateTrack(mixer);
  }
  ~Player() {
    if (mixer != nullptr) MIX_DestroyMixer(mixer);  // with its track
    if (audio != nullptr) MIX_DestroyAudio(audio);
    MIX_Quit();
    SDL_Quit();
  }
  Player(const Player&) = delete;
  Player& operator=(const Player&) = delete;

  bool play(const std::string& file) {
    auto* loaded = MIX_LoadAudio(mixer, file.c_str(), false);
    if (loaded == nullptr) return false;
    MIX_SetTrackAudio(track, loaded);
    if (audio != nullptr) MIX_DestroyAudio(audio);
    audio = loaded;
    return MIX_PlayTrack(track, 0);
  }
};

bool Music::available() { return true; }

void Music::set(bool on, int volume) {
  if (!on || files_.empty()) {
    timer_.Stop();
    player_.reset();
    return;
  }
  const bool start = !player_;
  if (start) player_ = std::make_unique<Player>();
  if (player_->track == nullptr) return player_.reset();
  // Hearing is not linear: half the volume should sound like half.
  const float part = static_cast<float>(volume) / 100;
  MIX_SetTrackGain(player_->track, part * part);
  if (!start) return;
  next();
}

void Music::next() {
  // Files that cannot be played are skipped.
  for (std::size_t i = 0; i < files_.size(); ++i) {
    const bool playing = player_->play(files_[at_]);
    at_ = (at_ + 1) % files_.size();
    if (!playing) continue;
    timer_.Start(500);
    return;
  }
  timer_.Stop();
  player_.reset();
}

#else

struct Music::Player {};
bool Music::available() { return false; }
void Music::set(bool, int) {}
void Music::next() {}

#endif

Music::Music(std::vector<std::string> files) : files_(std::move(files)) {
#ifdef GENERAL_HAS_SOUND
  timer_.Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
    if (player_ && !MIX_TrackPlaying(player_->track)) next();
  });
#endif
}

Music::~Music() = default;

}  // namespace general::ui

#include "ui/audio.hpp"

namespace pio {

namespace {
// In Sfx order.
const char* kSfxFiles[] = {"sfx_click", "sfx_dice", "sfx_build", "sfx_trade", "sfx_card",
                           "sfx_robber", "sfx_turn", "sfx_win", "sfx_bad"};
} // namespace

Audio::~Audio() {
    for (auto*& v : voices_)
        if (v) SDL_DestroyAudioStream(v);
    if (musicStream_) SDL_DestroyAudioStream(musicStream_);
    if (dev_) SDL_CloseAudioDevice(dev_);
    for (auto& c : clips_) SDL_free(c.data);
    SDL_free(music_.data);
}

bool Audio::load(Clip& c, const std::string& path) {
    if (!SDL_LoadWAV(path.c_str(), &c.spec, &c.data, &c.len)) {
        SDL_Log("Audio: can't load %s: %s", path.c_str(), SDL_GetError());
        return false;
    }
    return true;
}

bool Audio::init(const std::string& root) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("Audio: no audio (%s)", SDL_GetError());
        return false;
    }
    dev_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (!dev_) {
        SDL_Log("Audio: no playback device (%s)", SDL_GetError());
        return false;
    }
    static_assert(sizeof(kSfxFiles) / sizeof(kSfxFiles[0]) == static_cast<int>(Sfx::Count));
    for (int i = 0; i < static_cast<int>(Sfx::Count); ++i) load(clips_[i], root + kSfxFiles[i] + ".wav");
    load(music_, root + "music.wav");

    SDL_AudioSpec devSpec{};
    SDL_GetAudioDeviceFormat(dev_, &devSpec, nullptr);
    // All effects share one format (see tools/audio/make_audio.py); use the first loaded.
    SDL_AudioSpec src{SDL_AUDIO_S16, 1, 22050};
    for (auto& c : clips_)
        if (c.data) {
            src = c.spec;
            break;
        }
    for (auto*& v : voices_) {
        v = SDL_CreateAudioStream(&src, &devSpec);
        if (v) SDL_BindAudioStream(dev_, v);
    }
    if (music_.data) {
        musicStream_ = SDL_CreateAudioStream(&music_.spec, &devSpec);
        if (musicStream_) SDL_BindAudioStream(dev_, musicStream_);
    }
    setVolumes(5, 7);
    return true;
}

void Audio::setVolumes(int music, int effects) {
    musicGain_ = static_cast<float>(SDL_clamp(music, 0, 10)) / 10.0f;
    sfxGain_ = static_cast<float>(SDL_clamp(effects, 0, 10)) / 10.0f;
    if (musicStream_) {
        SDL_SetAudioStreamGain(musicStream_, musicGain_ * 0.6f);
        if (musicGain_ <= 0) SDL_ClearAudioStream(musicStream_);
    }
    for (auto* v : voices_)
        if (v) SDL_SetAudioStreamGain(v, sfxGain_);
}

void Audio::play(Sfx s) {
    if (!dev_ || sfxGain_ <= 0) return;
    const Clip& c = clips_[static_cast<int>(s)];
    if (!c.data) return;
    // A free voice if there is one, otherwise cut the oldest.
    SDL_AudioStream* v = nullptr;
    for (int i = 0; i < kVoices && !v; ++i) {
        SDL_AudioStream* cand = voices_[(nextVoice_ + i) % kVoices];
        if (cand && SDL_GetAudioStreamQueued(cand) == 0) v = cand;
    }
    if (!v) {
        v = voices_[nextVoice_];
        if (v) SDL_ClearAudioStream(v);
    }
    nextVoice_ = (nextVoice_ + 1) % kVoices;
    if (v) SDL_PutAudioStreamData(v, c.data, static_cast<int>(c.len));
}

void Audio::update() {
    if (!musicStream_ || musicGain_ <= 0) return;
    // Keep at least half a loop queued so it repeats without a gap.
    if (SDL_GetAudioStreamQueued(musicStream_) < static_cast<int>(music_.len / 2))
        SDL_PutAudioStreamData(musicStream_, music_.data, static_cast<int>(music_.len));
}

} // namespace pio

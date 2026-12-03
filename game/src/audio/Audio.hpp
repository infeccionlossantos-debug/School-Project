#pragma once

#include <string>

namespace gallimon {

// XAudio2. Si no hay dispositivo o el WAV no está, las llamadas no lanzan.
class Audio {
public:
    bool open();
    void close();

    void setMusicVolume(float volume);
    void setEffectVolume(float volume);
    float musicVolume() const { return musicVolume_; }
    float effectVolume() const { return effectVolume_; }

    // La misma ruta no reinicia la música que ya suena.
    bool playMusic(const std::string& path);
    void stopMusic();
    bool playEffect(const std::string& path);
    bool ready() const { return ready_; }

private:
    struct VoiceBank;
    VoiceBank* bank_ = nullptr;
    float musicVolume_ = 0.5f;
    float effectVolume_ = 0.8f;
    bool ready_ = false;
    std::string musicPath_;
};

}

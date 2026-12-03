#include "audio/Audio.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <xaudio2.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <map>
#include <vector>
#include <wrl/client.h>

namespace gallimon {
namespace {

struct SoundBuffer {
    WAVEFORMATEX format{};
    std::vector<BYTE> samples;
};

bool readWav(const std::string& path, SoundBuffer& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    auto read4 = [&](char tag[4]) { return static_cast<bool>(in.read(tag, 4)); };
    char riff[4]{};
    if (!read4(riff) || std::string(riff, 4) != "RIFF") return false;
    in.ignore(4);
    char wave[4]{};
    if (!read4(wave) || std::string(wave, 4) != "WAVE") return false;
    bool gotFormat = false;
    bool gotData = false;
    while (in && (!gotFormat || !gotData)) {
        char id[4]{};
        if (!read4(id)) break;
        uint32_t size = 0;
        in.read(reinterpret_cast<char*>(&size), 4);
        if (!in) break;
        const std::string chunk(id, 4);
        if (chunk == "fmt " && size >= 16) {
            uint16_t format = 0, channels = 0, bits = 0, block = 0;
            uint32_t rate = 0, byteRate = 0;
            in.read(reinterpret_cast<char*>(&format), 2);
            in.read(reinterpret_cast<char*>(&channels), 2);
            in.read(reinterpret_cast<char*>(&rate), 4);
            in.read(reinterpret_cast<char*>(&byteRate), 4);
            (void)byteRate;
            in.read(reinterpret_cast<char*>(&block), 2);
            in.read(reinterpret_cast<char*>(&bits), 2);
            if (size > 16) in.ignore(size - 16);
            if (format != 1 || (channels != 1 && channels != 2) || (bits != 8 && bits != 16) || rate == 0) return false;
            out.format = {};
            out.format.wFormatTag = WAVE_FORMAT_PCM;
            out.format.nChannels = channels;
            out.format.nSamplesPerSec = rate;
            out.format.wBitsPerSample = bits;
            out.format.nBlockAlign = static_cast<WORD>(channels * bits / 8);
            out.format.nAvgBytesPerSec = rate * out.format.nBlockAlign;
            gotFormat = true;
        } else if (chunk == "data") {
            out.samples.resize(size);
            in.read(reinterpret_cast<char*>(out.samples.data()), size);
            if (!in) return false;
            gotData = true;
        } else {
            in.ignore(size);
        }
        if (size & 1) in.ignore(1);
    }
    return gotFormat && gotData && !out.samples.empty();
}

struct Bank {
    Microsoft::WRL::ComPtr<IXAudio2> device;
    IXAudio2MasteringVoice* master = nullptr;
    IXAudio2SourceVoice* music = nullptr;
    struct EffectVoice {
        IXAudio2SourceVoice* voice = nullptr;
        uint32_t rate = 0;
        uint16_t channels = 0;
        uint16_t bits = 0;
    };
    std::vector<EffectVoice> effects;
    std::map<std::string, SoundBuffer> cache;
    SoundBuffer* musicSound = nullptr;
};

}  // namespace

struct Audio::VoiceBank : Bank {};

bool Audio::open() {
    close();
    bank_ = new VoiceBank();
    if (FAILED(XAudio2Create(bank_->device.GetAddressOf(), 0, XAUDIO2_DEFAULT_PROCESSOR))) {
        close();
        return false;
    }
    if (FAILED(bank_->device->CreateMasteringVoice(&bank_->master))) {
        close();
        return false;
    }
    ready_ = true;
    return true;
}

void Audio::close() {
    ready_ = false;
    musicPath_.clear();
    if (!bank_) return;
    if (bank_->music) {
        bank_->music->Stop();
        bank_->music->DestroyVoice();
        bank_->music = nullptr;
    }
    for (Bank::EffectVoice& slot : bank_->effects) {
        if (!slot.voice) continue;
        slot.voice->Stop();
        slot.voice->DestroyVoice();
    }
    bank_->effects.clear();
    if (bank_->master) {
        bank_->master->DestroyVoice();
        bank_->master = nullptr;
    }
    bank_->device.Reset();
    delete bank_;
    bank_ = nullptr;
}

void Audio::setMusicVolume(float volume) {
    musicVolume_ = std::clamp(volume, 0.f, 1.f);
    if (bank_ && bank_->music) bank_->music->SetVolume(musicVolume_);
}

void Audio::setEffectVolume(float volume) {
    effectVolume_ = std::clamp(volume, 0.f, 1.f);
    if (!bank_) return;
    for (Bank::EffectVoice& slot : bank_->effects) {
        if (slot.voice) slot.voice->SetVolume(effectVolume_);
    }
}

bool Audio::playMusic(const std::string& path) {
    if (!ready_ || !bank_ || path.empty()) return false;
    if (path == musicPath_ && bank_->music) return true;
    auto it = bank_->cache.find(path);
    if (it == bank_->cache.end()) {
        SoundBuffer loaded;
        if (!readWav(path, loaded)) return false;
        it = bank_->cache.emplace(path, std::move(loaded)).first;
    }
    if (bank_->music) {
        bank_->music->Stop();
        bank_->music->DestroyVoice();
        bank_->music = nullptr;
    }
    if (FAILED(bank_->device->CreateSourceVoice(&bank_->music, &it->second.format))) return false;
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = static_cast<UINT32>(it->second.samples.size());
    buffer.pAudioData = it->second.samples.data();
    buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
    if (FAILED(bank_->music->SubmitSourceBuffer(&buffer))) return false;
    bank_->music->SetVolume(musicVolume_);
    if (FAILED(bank_->music->Start())) return false;
    bank_->musicSound = &it->second;
    musicPath_ = path;
    return true;
}

void Audio::stopMusic() {
    musicPath_.clear();
    if (!bank_ || !bank_->music) return;
    bank_->music->Stop();
    bank_->music->FlushSourceBuffers();
}

bool Audio::playEffect(const std::string& path) {
    if (!ready_ || !bank_ || path.empty()) return false;
    auto it = bank_->cache.find(path);
    if (it == bank_->cache.end()) {
        SoundBuffer loaded;
        if (!readWav(path, loaded)) return false;
        it = bank_->cache.emplace(path, std::move(loaded)).first;
    }
    const WAVEFORMATEX& format = it->second.format;
    IXAudio2SourceVoice* voice = nullptr;
    Bank::EffectVoice* idle = nullptr;
    for (Bank::EffectVoice& slot : bank_->effects) {
        if (!slot.voice) continue;
        XAUDIO2_VOICE_STATE state{};
        slot.voice->GetState(&state);
        if (state.BuffersQueued != 0) continue;
        if (slot.rate == format.nSamplesPerSec && slot.channels == format.nChannels && slot.bits == format.wBitsPerSample) {
            voice = slot.voice;
            break;
        }
        if (!idle) idle = &slot;
    }
    if (!voice) {
        if (!idle && bank_->effects.size() >= 8) return false;
        if (idle && idle->voice) {
            idle->voice->Stop();
            idle->voice->DestroyVoice();
            idle->voice = nullptr;
        }
        IXAudio2SourceVoice* created = nullptr;
        if (FAILED(bank_->device->CreateSourceVoice(&created, &format))) return false;
        if (idle) {
            idle->voice = created;
            idle->rate = format.nSamplesPerSec;
            idle->channels = format.nChannels;
            idle->bits = format.wBitsPerSample;
            voice = created;
        } else {
            bank_->effects.push_back(Bank::EffectVoice{created, format.nSamplesPerSec, format.nChannels, format.wBitsPerSample});
            voice = created;
        }
    }
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = static_cast<UINT32>(it->second.samples.size());
    buffer.pAudioData = it->second.samples.data();
    buffer.Flags = XAUDIO2_END_OF_STREAM;
    voice->Stop();
    voice->FlushSourceBuffers();
    voice->SetVolume(effectVolume_);
    if (FAILED(voice->SubmitSourceBuffer(&buffer))) return false;
    return SUCCEEDED(voice->Start());
}

}  // namespace gallimon

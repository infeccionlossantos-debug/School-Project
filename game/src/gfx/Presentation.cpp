#include "gfx/Presentation.hpp"

#include "json/Json.hpp"

#include <algorithm>
#include <filesystem>

namespace gallimon {
namespace {

AnimClip readClip(const Json& json, const AnimClip& fallback) {
    AnimClip clip = fallback;
    if (!json.isObject()) return clip;
    if (const Json* frames = json.find("frames"); frames && frames->isArray() && !frames->array().empty()) {
        clip.frames.clear();
        for (const Json& frame : frames->array()) {
            if (frame.isNumber()) clip.frames.push_back(static_cast<int>(frame.number()));
        }
        if (clip.frames.empty()) clip.frames = fallback.frames;
    }
    if (json.contains("seconds")) clip.seconds = static_cast<float>(json.numberOr("seconds", clip.seconds));
    if (clip.seconds < 0.02f) clip.seconds = 0.02f;
    return clip;
}

}  // namespace

int animFrame(const AnimClip& clip, double time, bool loop) {
    if (clip.frames.empty()) return 0;
    const double step = clip.seconds > 0.f ? clip.seconds : 0.15;
    int index = static_cast<int>(time / step);
    if (index < 0) index = 0;
    const int count = static_cast<int>(clip.frames.size());
    if (loop) index %= count;
    else if (index >= count) index = count - 1;
    return clip.frames[static_cast<std::size_t>(index)];
}

int Presentation::loadPicture(const std::string& relative, Renderer* gfx) {
    if (relative.empty() || !gfx) return -1;
    const std::filesystem::path file = std::filesystem::path(root_) / relative;
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error)) return -1;
    return gfx->loadImage(file.string());
}

SpriteSet Presentation::loadSet(const Json& json, Renderer* gfx, const SpriteSet& base) {
    SpriteSet set = base;
    set.sheet = -1;
    set.pictures.clear();
    if (!json.isObject()) return set;
    if (json.contains("frameWidth")) set.frameW = std::max(1, static_cast<int>(json.numberOr("frameWidth", set.frameW)));
    if (json.contains("frameHeight")) set.frameH = std::max(1, static_cast<int>(json.numberOr("frameHeight", set.frameH)));
    if (json.contains("columns")) set.columns = std::max(1, static_cast<int>(json.numberOr("columns", set.columns)));
    if (const Json* files = json.find("files"); files && files->isArray()) {
        for (const Json& file : files->array()) {
            if (file.isString()) set.pictures.push_back(loadPicture(file.string(), gfx));
        }
        if (!set.pictures.empty()) set.columns = static_cast<int>(set.pictures.size());
    }
    if (auto sheet = json.optionalString("sheet")) set.sheet = loadPicture(*sheet, gfx);
    if (const Json* clips = json.find("clips"); clips && clips->isObject()) {
        for (const auto& [name, value] : clips->object()) {
            const AnimClip fallback = clips_.count(name) ? clips_.at(name) : idle_;
            set.clips[name] = readClip(value, fallback);
        }
    }
    return set;
}

bool Presentation::load(const std::string& manifestPath, Renderer* gfx) {
    try {
        const Json json = Json::loadFile(manifestPath);
        root_ = std::filesystem::path(manifestPath).parent_path().string();
        displayScale_ = static_cast<float>(json.numberOr("displayScale", 2));
        if (displayScale_ < 0.25f) displayScale_ = 0.25f;
        transitionSeconds_ = static_cast<float>(json.numberOr("transitionSeconds", 0.25));
        if (transitionSeconds_ < 0.05f) transitionSeconds_ = 0.05f;
        musicVolume_ = static_cast<float>(json.numberOr("musicVolume", 0.5));
        effectVolume_ = static_cast<float>(json.numberOr("effectVolume", 0.8));
        clips_.clear();
        idle_ = AnimClip{{0, 1}, 0.4f};
        if (const Json* clips = json.find("clips"); clips && clips->isObject()) {
            for (const auto& [name, value] : clips->object()) clips_[name] = readClip(value, idle_);
        }
        if (clips_.count("idle")) idle_ = clips_.at("idle");
        const int frameW = std::max(1, static_cast<int>(json.numberOr("frameWidth", 128)));
        const int frameH = std::max(1, static_cast<int>(json.numberOr("frameHeight", 128)));
        const int columns = std::max(1, static_cast<int>(json.numberOr("columns", 14)));
        ActorArt base;
        base.back.frameW = base.front.frameW = frameW;
        base.back.frameH = base.front.frameH = frameH;
        base.back.columns = base.front.columns = columns;
        base.back.clips = base.front.clips = clips_;
        fallback_ = base;
        if (const Json* fallback = json.find("default"); fallback) fallback_ = loadActor(*fallback, gfx, base);
        species_.clear();
        types_.clear();
        if (const Json* species = json.find("species"); species && species->isObject()) {
            for (const auto& [id, value] : species->object()) species_[id] = loadActor(value, gfx, fallback_);
        }
        if (const Json* types = json.find("types"); types && types->isObject()) {
            for (const auto& [id, value] : types->object()) types_[id] = loadActor(value, gfx, fallback_);
        }
        arena_ = ArenaView{};
        const std::string arenaId = json.textOr("arena", "");
        if (const Json* arenas = json.find("arenas"); arenas && arenas->isObject()) {
            const Json* chosen = arenaId.empty() ? nullptr : arenas->find(arenaId);
            if (!chosen && !arenas->object().empty()) chosen = &arenas->object().begin()->second;
            if (chosen && chosen->isObject()) {
                arena_.id = arenaId.empty() ? arenas->object().begin()->first : arenaId;
                if (auto image = chosen->optionalString("image")) arena_.image = loadPicture(*image, gfx);
                if (const Json* player = chosen->find("player"); player && player->isObject()) {
                    arena_.playerX = static_cast<float>(player->numberOr("x", arena_.playerX));
                    arena_.playerY = static_cast<float>(player->numberOr("y", arena_.playerY));
                }
                if (const Json* enemy = chosen->find("enemy"); enemy && enemy->isObject()) {
                    arena_.enemyX = static_cast<float>(enemy->numberOr("x", arena_.enemyX));
                    arena_.enemyY = static_cast<float>(enemy->numberOr("y", arena_.enemyY));
                }
                arena_.shadow = chosen->optionalBool("shadow").value_or(true);
                arena_.platform = chosen->optionalBool("platform").value_or(true);
            }
        }
        effects_.clear();
        if (const Json* effects = json.find("effects"); effects && effects->isObject()) {
            for (const auto& [name, value] : effects->object()) {
                if (value.isString()) effects_[name] = loadPicture(value.string(), gfx);
            }
        }
        sounds_.clear();
        if (const Json* audio = json.find("audio"); audio && audio->isObject()) {
            for (const auto& [name, value] : audio->object()) {
                if (!value.isString() || value.string().empty()) continue;
                sounds_[name] = (std::filesystem::path(root_) / value.string()).string();
            }
        }
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

ActorArt Presentation::loadActor(const Json& json, Renderer* gfx, const ActorArt& base) {
    ActorArt art = base;
    auto take = [&](const char* key, SpriteSet& slot) {
        const Json* value = json.find(key);
        if (!value) return;
        if (value->isString()) {
            slot.pictures.clear();
            slot.sheet = loadPicture(value->string(), gfx);
            return;
        }
        if (value->isObject()) slot = loadSet(*value, gfx, slot);
    };
    if (json.isObject()) {
        take("back", art.back);
        take("front", art.front);
    }
    return art;
}

const SpriteSet* facing(const ActorArt& art, bool back) {
    const SpriteSet& wanted = back ? art.back : art.front;
    if (wanted.usable()) return &wanted;
    const SpriteSet& other = back ? art.front : art.back;
    if (other.usable()) return &other;
    return nullptr;
}

const SpriteSet* Presentation::actor(const std::string& species, const std::string& tipo, bool back) const {
    if (!species.empty()) {
        const auto it = species_.find(species);
        if (it != species_.end()) {
            if (const SpriteSet* set = facing(it->second, back)) return set;
        }
    }
    if (!tipo.empty()) {
        const auto it = types_.find(tipo);
        if (it != types_.end()) {
            if (const SpriteSet* set = facing(it->second, back)) return set;
        }
    }
    return facing(fallback_, back);
}

const AnimClip* Presentation::clip(const std::string& name) const {
    const auto shared = clips_.find(name);
    if (shared != clips_.end() && !shared->second.frames.empty()) return &shared->second;
    if (name == "idle" && !idle_.frames.empty()) return &idle_;
    return nullptr;
}

const AnimClip* Presentation::clip(const SpriteSet& set, const std::string& name) const {
    const auto own = set.clips.find(name);
    if (own != set.clips.end() && !own->second.frames.empty()) return &own->second;
    const auto shared = clips_.find(name);
    if (shared != clips_.end() && !shared->second.frames.empty()) return &shared->second;
    if (name != "idle" && !idle_.frames.empty()) return &idle_;
    return nullptr;
}

int Presentation::effect(const std::string& name) const {
    const auto it = effects_.find(name);
    return it == effects_.end() ? -1 : it->second;
}

const std::string& Presentation::sound(const std::string& name) const {
    const auto it = sounds_.find(name);
    return it == sounds_.end() ? empty_ : it->second;
}

}  // namespace gallimon

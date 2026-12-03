#pragma once

#include "gfx/Renderer.hpp"

#include <map>
#include <string>
#include <vector>

namespace gallimon {

struct AnimClip {
    std::vector<int> frames;
    float seconds = 0.15f;
};

// Fotograma visible. Si el clip se acaba y no hace bucle, se queda en el último.
int animFrame(const AnimClip& clip, double time, bool loop);

struct SpriteSet {
    int sheet = -1;
    std::vector<int> pictures;
    int frameW = 128;
    int frameH = 128;
    int columns = 1;
    std::map<std::string, AnimClip> clips;
    bool usable() const { return sheet >= 0 || !pictures.empty(); }
};

struct ActorArt {
    SpriteSet back;
    SpriteSet front;
};

struct ArenaView {
    std::string id;
    int image = -1;
    float playerX = 300;
    float playerY = 470;
    float enemyX = 980;
    float enemyY = 420;
    bool shadow = true;
    bool platform = true;
};

// Manifiesto de assets/presentation.json. Si falta un archivo, el dibujo de reserva sigue.
class Presentation {
public:
    bool load(const std::string& manifestPath, Renderer* gfx);

    // back = espalda, la vista del jugador. front = el rival de cara.
    const SpriteSet* actor(const std::string& species, const std::string& tipo, bool back) const;
    const AnimClip* clip(const std::string& name) const;
    const AnimClip* clip(const SpriteSet& set, const std::string& name) const;
    const ArenaView* arena() const { return arena_.image >= 0 || !arena_.id.empty() ? &arena_ : nullptr; }
    int effect(const std::string& name) const;

    float displayScale() const { return displayScale_; }
    float transitionSeconds() const { return transitionSeconds_; }
    float musicVolume() const { return musicVolume_; }
    float effectVolume() const { return effectVolume_; }
    const std::string& sound(const std::string& name) const;
    const std::string& root() const { return root_; }

private:
    SpriteSet loadSet(const class Json& json, Renderer* gfx, const SpriteSet& base);
    ActorArt loadActor(const class Json& json, Renderer* gfx, const ActorArt& base);
    int loadPicture(const std::string& relative, Renderer* gfx);

    std::string root_;
    float displayScale_ = 2;
    float transitionSeconds_ = 0.25f;
    float musicVolume_ = 0.5f;
    float effectVolume_ = 0.8f;
    AnimClip idle_{{0, 1}, 0.4f};
    std::map<std::string, AnimClip> clips_;
    ActorArt fallback_;
    std::map<std::string, ActorArt> species_;
    std::map<std::string, ActorArt> types_;
    ArenaView arena_;
    std::map<std::string, int> effects_;
    std::map<std::string, std::string> sounds_;
    std::string empty_;
};

}

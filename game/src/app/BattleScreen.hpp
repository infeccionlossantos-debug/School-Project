#pragma once

#include "sim/Battle.hpp"
#include "sim/Model.hpp"
#include "ui/Widgets.hpp"

#include <string>
#include <vector>

namespace gallimon {

class Audio;
class Catalog;
class Presentation;
class Renderer;

struct FloatText {
    float x = 0;
    float y = 0;
    float age = 0;
    float life = 1.1f;
    float size = 28;
    int amount = 0;
    Color color{1, 1, 1, 1};
};

struct HpView {
    double hp = 1;
    double maxHp = 1;
    double ghost = 1;
    double ghostDelay = 0;
    bool ghostMoving = false;
    float flash = 0;
    float chunk = 0;
    float chunkLife = 0;
    float heal = 0;
};

// Pantalla de combate. Lee el motor y no calcula daño.
class BattleScreen {
public:
    void start(const Catalog& catalog, Battle& battle, Profile& profile, const Chicken& player, const Chicken& enemy);
    void bindAv(const Presentation* visuals, Audio* audio);
    void update(double dt);
    void pointer(float x, float y);
    std::string click(float x, float y);
    void draw(Renderer& gfx);
    bool busy() const { return busy_; }
    bool showingResult() const { return result_; }
    const HpView& hpView(int side) const { return bar_[side]; }
    const SideSnap& shownSide(int side) const { return shown_[side]; }
    double selectionTimer() const { return timer_; }
    void setSelectionTimer(double seconds) { timer_ = seconds; }
    void setTimerHold(bool hold) { timerHold_ = hold; }
    void setPaused(bool paused) { paused_ = paused; }
    const std::string& clipName(int side) const { return clipName_[side]; }
    double clipTime(int side) const { return clipTime_[side]; }

private:
    void syncButtons();
    void playNext();
    void applyCue(const BattleCue& cue);
    void beginCue(const BattleCue& cue);
    void settleClips();
    double clipLength(int side, const std::string& name) const;
    bool defeated(int side) const;
    void submit(const std::string& id);

    const Catalog* catalog_ = nullptr;
    Battle* battle_ = nullptr;
    Chicken player_{};
    Chicken enemy_{};
    UiLayer ui_;
    std::vector<BattleLog> shownLog_;
    SideSnap shown_[2]{};
    HpView bar_[2]{};
    std::size_t cueAt_ = 0;
    int phase_ = 0;
    int hit_ = 0;
    double phaseTime_ = 0;
    bool impactDone_ = false;
    bool busy_ = false;
    bool result_ = false;
    bool outcome_ = false;
    int panel_ = 0;
    double timer_ = 30;
    bool timerOn_ = false;
    bool timerHold_ = false;
    bool paused_ = false;
    float lunge_ = 0;
    float recoil_ = 0;
    int lungeActor_ = 0;
    float pose_ = 0;
    std::string poseName_;
    std::vector<FloatText> floats_;
    Profile* profile_ = nullptr;
    const Presentation* visuals_ = nullptr;
    Audio* audio_ = nullptr;
    std::string clipName_[2];
    double clipTime_[2] = {};
    bool resultSound_ = false;
    float pointerX_ = 0;
    float pointerY_ = 0;
    bool pointerValid_ = false;
};

}

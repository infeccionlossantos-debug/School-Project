#include "app/BattleScreen.hpp"

#include "audio/Audio.hpp"
#include "data/Catalog.hpp"
#include "gfx/Presentation.hpp"
#include "gfx/Renderer.hpp"
#include "text/Text.hpp"

#include <algorithm>
#include <cmath>

namespace gallimon {
namespace {

Color rgb(int r, int g, int b, float a = 1) {
    return Color{r / 255.f, g / 255.f, b / 255.f, a};
}

float smooth(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

Color damageColor(int amount) {
    if (amount >= 80) return rgb(255, 48, 48);
    if (amount >= 16) return rgb(255, 90, 32);
    if (amount >= 8) return rgb(255, 154, 26);
    if (amount >= 4) return rgb(255, 225, 74);
    return rgb(255, 255, 255);
}

float damageSize(int amount) {
    if (amount <= 3) return 28.f + static_cast<float>(amount - 1) * 4.f;
    if (amount <= 7) return 38.f + static_cast<float>(amount - 4) * 4.f;
    if (amount <= 15) return 52.f + static_cast<float>(amount - 8) * 2.f;
    if (amount <= 50) return 68.f + (static_cast<float>(amount - 16) / 34.f) * 12.f;
    return 84.f + std::min(1.f, static_cast<float>(amount - 51) / 49.f) * 18.f;
}

Color logColor(const std::string& kind) {
    if (kind == "damage") return rgb(255, 107, 107);
    if (kind == "critical") return rgb(255, 45, 45);
    if (kind == "info") return rgb(255, 216, 102);
    if (kind == "enemy-damage") return rgb(107, 170, 255);
    if (kind == "enemy-critical") return rgb(61, 142, 255);
    if (kind == "enemy-info") return rgb(107, 205, 255);
    if (kind == "turn") return rgb(136, 146, 176);
    return rgb(180, 180, 180);
}

const char* statusIcon(const std::string& id) {
    if (id == "paralizado") return tr("PAR", "PAR");
    if (id == "dormido") return tr("DOR", "SLP");
    if (id == "envenenado") return tr("ENV", "PSN");
    if (id == "sangrando") return tr("SAN", "BLD");
    if (id == "miedo") return tr("MIE", "AFR");
    if (id == "confusion") return tr("CON", "CNF");
    return "";
}

Color statusColor(const std::string& id) {
    if (id == "paralizado") return rgb(245, 208, 0);
    if (id == "dormido") return rgb(142, 180, 255);
    if (id == "envenenado") return rgb(126, 211, 33);
    if (id == "sangrando") return rgb(231, 76, 60);
    if (id == "miedo") return rgb(201, 160, 255);
    if (id == "confusion") return rgb(255, 138, 216);
    return rgb(255, 255, 255);
}

void drawRooster(Renderer& gfx, float x, float y, float face, Color body, float bob, float squash, float glow) {
    const float s = face < 0 ? -1.f : 1.f;
    y += bob;
    gfx.fillEllipse(x, y + 8, 46, 14, rgb(0, 0, 0, 0.28f));
    if (glow > 0) gfx.fillEllipse(x, y - 28, 58, 48, Color{0.2f, 0.9f, 0.4f, 0.25f * glow});
    gfx.fillEllipse(x - 34 * s, y - 18, 16, 12 * squash, Color{body.r * 0.75f, body.g * 0.75f, body.b * 0.75f, 1});
    gfx.fillEllipse(x, y - 24, 34, 26 * squash, body);
    gfx.fillEllipse(x + 24 * s, y - 48, 16, 15, body);
    gfx.fillEllipse(x + 30 * s, y - 62, 8, 10, rgb(220, 40, 40));
    gfx.fillEllipse(x + 38 * s, y - 48, 10, 5, rgb(255, 176, 48));
    gfx.fillEllipse(x + 28 * s, y - 52, 3, 3, rgb(20, 20, 20));
    gfx.fillRect(x - 8, y - 2, 4, 16, rgb(90, 60, 30), 1);
    gfx.fillRect(x + 8, y - 2, 4, 16, rgb(90, 60, 30), 1);
    gfx.fillEllipse(x - 18 * s, y - 30, 14, 10 * squash, Color{body.r * 0.85f, body.g * 0.85f, body.b * 0.85f, 1});
}

void drawPlatform(Renderer& gfx, float x, float y, Color color) {
    gfx.fillEllipse(x, y + 8, 110, 28, rgb(0, 0, 0, 0.25f));
    gfx.fillEllipse(x, y, 100, 22, color);
    gfx.fillEllipse(x, y - 4, 78, 12, Color{std::min(1.f, color.r + 0.12f), std::min(1.f, color.g + 0.1f), std::min(1.f, color.b + 0.08f), 1});
}

}  // namespace

void BattleScreen::bindAv(const Presentation* visuals, Audio* audio) {
    visuals_ = visuals;
    audio_ = audio;
}

void BattleScreen::start(const Catalog& catalog, Battle& battle, Profile& profile, const Chicken& player, const Chicken& enemy) {
    catalog_ = &catalog;
    battle_ = &battle;
    profile_ = &profile;
    player_ = player;
    enemy_ = enemy;
    shownLog_.clear();
    floats_.clear();
    cueAt_ = 0;
    busy_ = false;
    result_ = false;
    outcome_ = false;
    panel_ = 0;
    timer_ = static_cast<double>(catalog.settings().duel.turnTime);
    timerOn_ = true;
    timerHold_ = false;
    paused_ = false;
    lunge_ = 0;
    recoil_ = 0;
    pose_ = 0;
    poseName_.clear();
    resultSound_ = false;
    clipName_[0] = clipName_[1] = "idle";
    clipTime_[0] = clipTime_[1] = 0;
    for (int side = 0; side < 2; ++side) {
        shown_[side] = battle.preview(side);
        bar_[side].hp = shown_[side].hp;
        bar_[side].maxHp = shown_[side].maxHp;
        bar_[side].ghost = shown_[side].maxHp > 0 ? shown_[side].hp / shown_[side].maxHp : 0;
        bar_[side].ghostDelay = 0;
        bar_[side].ghostMoving = false;
        bar_[side].flash = 0;
        bar_[side].chunk = 0;
        bar_[side].chunkLife = 0;
        bar_[side].heal = 0;
    }
    syncButtons();
}

void BattleScreen::applyCue(const BattleCue& cue) {
    for (int side = 0; side < 2; ++side) {
        const double previous = bar_[side].hp;
        const double next = cue.snap[side].hp;
        const double maxHp = std::max(1.0, cue.snap[side].maxHp);
        bar_[side].hp = next;
        bar_[side].maxHp = maxHp;
        shown_[side] = cue.snap[side];
        const double oldPct = previous / maxHp;
        const double newPct = next / maxHp;
        if (next < previous - 0.01) {
            bar_[side].ghostDelay = 1.0;
            bar_[side].ghostMoving = false;
            bar_[side].flash = 0.35f;
            bar_[side].chunk = static_cast<float>(std::max(0.0, oldPct - newPct));
            bar_[side].chunkLife = 1.f;
        } else if (next > previous + 0.01) {
            bar_[side].ghost = newPct;
            bar_[side].ghostDelay = 0;
            bar_[side].ghostMoving = false;
            bar_[side].chunk = 0;
            bar_[side].heal = 0.6f;
        }
    }
    int lossSide = -1;
    int loss = 0;
    for (int side = 0; side < 2; ++side) {
        if (cue.delta[side] < -0.01) {
            const int amount = static_cast<int>(std::floor(-cue.delta[side] + 0.001));
            if (amount > loss) {
                loss = amount;
                lossSide = side;
            }
        }
    }
    if (lossSide >= 0 && loss > 0) {
        FloatText number;
        number.amount = loss;
        number.size = damageSize(loss);
        number.life = loss >= 80 ? 1.3f : 1.1f;
        number.color = damageColor(loss);
        number.x = lossSide == 0 ? 300.f : 980.f;
        number.y = lossSide == 0 ? 390.f : 330.f;
        floats_.clear();
        floats_.push_back(number);
    }
    if (!audio_ || !visuals_ || cue.kind != BattleCue::Kind::Action) return;
    bool crit = false;
    for (const BattleLog& line : cue.lines) {
        if (line.kind.find("critical") != std::string::npos) crit = true;
    }
    const bool heal = cue.pose == "heal" || cue.delta[cue.actor] > 0.5;
    if (crit) audio_->playEffect(visuals_->sound("crit"));
    else if (heal) audio_->playEffect(visuals_->sound("heal"));
    else if (cue.hits > 0) audio_->playEffect(visuals_->sound("attack"));
    if (!crit && (cue.delta[0] < -0.5 || cue.delta[1] < -0.5)) audio_->playEffect(visuals_->sound("hurt"));
}

void BattleScreen::beginCue(const BattleCue& cue) {
    for (const BattleLog& line : cue.lines) shownLog_.push_back(line);
    phase_ = 0;
    phaseTime_ = 0;
    hit_ = 0;
    impactDone_ = false;
    lungeActor_ = cue.actor;
    poseName_ = cue.pose;
    if (cue.kind == BattleCue::Kind::Action) {
        bool crit = false;
        for (const BattleLog& line : cue.lines) {
            if (line.kind.find("critical") != std::string::npos) crit = true;
        }
        std::string clip = "idle";
        if (cue.hits >= 2) clip = crit ? "crit" : "attack2";
        else if (cue.hits == 1) clip = crit ? "crit" : (cue.delta[cue.actor] > 0.5 ? "drain" : "attack");
        else if (cue.pose == "heal") clip = "heal";
        else if (cue.pose == "defense" || cue.pose == "item") clip = "buff";
        else if (cue.pose == "debuff") clip = "debuff";
        clipName_[cue.actor] = clip;
        clipTime_[cue.actor] = 0;
        const int other = cue.actor == 0 ? 1 : 0;
        if (cue.delta[other] < -0.5) {
            clipName_[other] = "hurt";
            clipTime_[other] = 0;
        }
    }
    if (cue.kind == BattleCue::Kind::Action && cue.hits <= 0) {
        applyCue(cue);
        impactDone_ = true;
    }
}

void BattleScreen::playNext() {
    if (!battle_ || cueAt_ >= battle_->cues().size()) {
        busy_ = false;
        lunge_ = 0;
        recoil_ = 0;
        pose_ = 0;
        if (battle_ && !battle_->active()) {
            result_ = true;
            timerOn_ = false;
            clipName_[0] = battle_->winner() == 0 ? "win" : "faint";
            clipName_[1] = battle_->winner() == 1 ? "win" : "faint";
            clipTime_[0] = clipTime_[1] = 0;
            if (audio_ && visuals_ && !resultSound_) {
                resultSound_ = true;
                audio_->playEffect(visuals_->sound(battle_->winner() == 0 ? "win" : "lose"));
            }
            if (!outcome_ && profile_) {
                battle_->applyOutcome(profile_->chicken, profile_->items);
                outcome_ = true;
            }
        } else if (battle_ && battle_->active()) {
            timer_ = static_cast<double>(catalog_->settings().duel.turnTime);
            timerOn_ = true;
            panel_ = 0;
        }
        syncButtons();
        return;
    }
    beginCue(battle_->cues()[cueAt_]);
}

double BattleScreen::clipLength(int side, const std::string& name) const {
    if (!visuals_) return 0;
    const AnimClip* clip = nullptr;
    if (side >= 0 && side <= 1) {
        const Chicken& bird = side == 0 ? player_ : enemy_;
        if (const SpriteSet* set = visuals_->actor(bird.species, bird.tipo, side == 0)) {
            const auto own = set->clips.find(name);
            if (own != set->clips.end() && !own->second.frames.empty()) clip = &own->second;
        }
    }
    if (!clip) clip = visuals_->clip(name);
    if (!clip || clip->frames.empty() || clip->seconds <= 0.f) return 0;
    return static_cast<double>(clip->frames.size()) * static_cast<double>(clip->seconds);
}

bool BattleScreen::defeated(int side) const {
    if (side < 0 || side > 1) return false;
    if (bar_[side].hp <= 0.01) return true;
    return result_ && battle_ && battle_->winner() >= 0 && battle_->winner() != side;
}

void BattleScreen::settleClips() {
    for (int side = 0; side < 2; ++side) {
        const std::string& name = clipName_[side];
        if (name.empty() || name == "idle" || name == "win" || name == "faint") continue;
        const double length = clipLength(side, name);
        if (length <= 0 || clipTime_[side] < length) continue;
        clipName_[side] = defeated(side) ? "faint" : "idle";
        clipTime_[side] = 0;
    }
}

void BattleScreen::submit(const std::string& id) {
    if (!battle_ || !catalog_ || busy_ || result_) return;
    const std::size_t before = battle_->cues().size();
    bool acted = false;
    if (id == "surrender") {
        battle_->surrender(0);
        acted = true;
    } else if (id.rfind("ability:", 0) == 0) {
        acted = battle_->selectAbility(0, id.substr(8));
        if (acted && battle_->active() && battle_->fighter(1).action.empty()) battle_->chooseNpc(1);
    } else if (id.rfind("item:", 0) == 0 && profile_) {
        acted = battle_->selectItem(0, id.substr(5), profile_->items);
        if (acted && battle_->active() && battle_->fighter(1).action.empty()) battle_->chooseNpc(1);
    } else if (id == "timeout") {
        acted = battle_->selectTimeout(0);
        if (acted && battle_->active() && battle_->fighter(1).action.empty()) battle_->chooseNpc(1);
    }
    if (!acted) return;
    timerOn_ = false;
    panel_ = 0;
    busy_ = true;
    cueAt_ = before;
    playNext();
    syncButtons();
}

void BattleScreen::update(double dt) {
    if (paused_) return;
    if (dt > 0.1) dt = 0.1;
    for (int side = 0; side < 2; ++side) {
        HpView& bar = bar_[side];
        if (bar.flash > 0) bar.flash = std::max(0.f, bar.flash - static_cast<float>(dt));
        if (bar.heal > 0) bar.heal = std::max(0.f, bar.heal - static_cast<float>(dt));
        if (bar.chunkLife > 0) bar.chunkLife = std::max(0.f, bar.chunkLife - static_cast<float>(dt));
        if (bar.chunkLife <= 0) bar.chunk = 0;
        if (bar.ghostDelay > 0) {
            bar.ghostDelay -= dt;
            if (bar.ghostDelay <= 0) bar.ghostMoving = true;
        } else if (bar.ghostMoving) {
            const double target = bar.maxHp > 0 ? bar.hp / bar.maxHp : 0;
            const double step = dt / 0.75;
            if (bar.ghost > target) bar.ghost = std::max(target, bar.ghost - step);
            else bar.ghostMoving = false;
        }
    }
    for (FloatText& number : floats_) number.age += static_cast<float>(dt);
    clipTime_[0] += dt;
    clipTime_[1] += dt;
    settleClips();
    floats_.erase(std::remove_if(floats_.begin(), floats_.end(), [](const FloatText& number) { return number.age >= number.life; }), floats_.end());

    if (timerOn_ && !timerHold_ && battle_ && battle_->active() && !busy_ && !result_) {
        timer_ -= dt;
        if (timer_ <= 0) {
            timer_ = 0;
            timerOn_ = false;
            submit("timeout");
        }
    }

    if (!busy_ || !battle_ || cueAt_ >= battle_->cues().size()) {
        syncButtons();
        return;
    }
    const BattleCue& cue = battle_->cues()[cueAt_];
    const DuelTiming& duel = catalog_->settings().duel;
    phaseTime_ += dt;
    const float approach = 0.12f;
    const float back = 0.12f;
    const float hold = std::max(0.05f, duel.lungeHold / 1000.f);
    const float gap = std::max(0.f, duel.lungeGap / 1000.f);
    const float distance = 180.f * static_cast<float>(duel.lungeDistance);
    const float recoilDistance = 180.f * static_cast<float>(duel.lungeRecoil);

    auto advance = [&]() {
        ++cueAt_;
        playNext();
    };

    if (cue.kind == BattleCue::Kind::Gap) {
        lunge_ = 0;
        recoil_ = 0;
        if (phaseTime_ >= duel.attackGap / 1000.0) advance();
        return;
    }
    if (cue.kind == BattleCue::Kind::Banner) {
        if (phaseTime_ >= 0.05) advance();
        return;
    }
    if (cue.hits <= 0) {
        float duration = 0.35f;
        if (cue.pose == "defense" || cue.pose == "debuff") duration = 0.55f;
        if (cue.pose == "heal") duration = 0.45f;
        pose_ = cue.pose.empty() ? 0.f : static_cast<float>(std::sin(phaseTime_ * 18.0));
        if (phaseTime_ >= duration) {
            pose_ = 0;
            advance();
        }
        return;
    }

    const float dir = cue.actor == 0 ? 1.f : -1.f;
    if (phase_ == 0) {
        const float t = smooth(static_cast<float>(phaseTime_ / approach));
        lunge_ = dir * distance * t;
        recoil_ = -dir * recoilDistance * t;
        if (phaseTime_ >= approach) {
            phase_ = 1;
            phaseTime_ = 0;
            if (!impactDone_) {
                applyCue(cue);
                impactDone_ = true;
            }
        }
    } else if (phase_ == 1) {
        lunge_ = dir * distance;
        recoil_ = -dir * recoilDistance;
        if (phaseTime_ >= hold) {
            phase_ = 2;
            phaseTime_ = 0;
        }
    } else if (phase_ == 2) {
        const float t = 1.f - smooth(static_cast<float>(phaseTime_ / back));
        lunge_ = dir * distance * t;
        recoil_ = -dir * recoilDistance * t;
        if (phaseTime_ >= back) {
            ++hit_;
            if (hit_ < cue.hits) {
                phase_ = 3;
                phaseTime_ = 0;
                lunge_ = 0;
                recoil_ = 0;
            } else {
                lunge_ = 0;
                recoil_ = 0;
                advance();
            }
        }
    } else if (phaseTime_ >= gap) {
        phase_ = 0;
        phaseTime_ = 0;
    }
}

void BattleScreen::syncButtons() {
    ui_.clear();
    auto keepPointer = [&]() {
        if (pointerValid_) ui_.pointer(pointerX_, pointerY_);
    };
    if (!battle_ || !catalog_) {
        keepPointer();
        return;
    }
    if (result_) {
        UiButton again;
        again.id = "continue";
        again.label = tr("Continuar", "Continue");
        again.rect = {540, 470, 200, 48};
        again.style = 5;
        ui_.add(again);
        keepPointer();
        return;
    }
    if (busy_ || !battle_->active()) {
        keepPointer();
        return;
    }
    if (panel_ == 1) {
        float y = 318;
        for (const std::string& id : battle_->fighter(0).abilities) {
            const Ability* ability = catalog_->findAbility(id);
            const int pp = shown_[0].pp.count(id) ? shown_[0].pp.at(id) : 0;
            UiButton button;
            button.id = "ability:" + id;
            button.label = ability ? shown("abilities", ability->id, "label", ability->label) : id;
            button.detail = "PP " + std::to_string(pp);
            if (ability && !ability->desc.empty()) button.label += "  " + shown("abilities", ability->id, "desc", ability->desc);
            button.rect = {430, y, 420, 46};
            button.style = 3;
            button.enabled = pp > 0;
            y += 54;
            ui_.add(button);
        }
        UiButton back;
        back.id = "back";
        back.label = tr("Volver", "Back");
        back.rect = {430, 560, 420, 36};
        back.style = 4;
        ui_.add(back);
        keepPointer();
        return;
    }
    if (panel_ == 2) {
        float y = 330;
        const int left = std::max(0, catalog_->settings().maxItemsPerBattle - battle_->fighter(0).itemsUsed);
        for (const BattleItem& item : catalog_->settings().battleItems) {
            const int qty = profile_ && profile_->items.count(item.item) ? profile_->items.at(item.item) : 0;
            UiButton button;
            button.id = "item:" + item.item;
            button.label = shown("items", item.item, "label", item.label);
            button.detail = shown("items", item.item, "desc", item.desc) + "  x" + std::to_string(qty);
            button.rect = {460, y, 360, 42};
            button.style = 3;
            button.enabled = qty > 0 && left > 0;
            y += 48;
            ui_.add(button);
        }
        UiButton back;
        back.id = "back";
        back.label = tr("Volver", "Back");
        back.rect = {460, 540, 360, 36};
        back.style = 4;
        ui_.add(back);
        keepPointer();
        return;
    }
    UiButton attack;
    attack.id = "attack";
    attack.label = tr("ATACAR", "FIGHT");
    attack.rect = {430, 468, 190, 54};
    attack.style = 0;
    ui_.add(attack);
    UiButton items;
    items.id = "items";
    items.label = tr("ITEMS", "ITEMS");
    items.rect = {660, 468, 190, 54};
    items.style = 1;
    ui_.add(items);
    UiButton surrender;
    surrender.id = "surrender";
    surrender.label = tr("Rendirse", "Forfeit");
    surrender.rect = {520, 534, 240, 34};
    surrender.style = 2;
    ui_.add(surrender);
    keepPointer();
}

void BattleScreen::pointer(float x, float y) {
    pointerX_ = x;
    pointerY_ = y;
    pointerValid_ = true;
    syncButtons();
}

std::string BattleScreen::click(float x, float y) {
    syncButtons();
    const std::string id = ui_.click(x, y);
    if (id.empty() || busy_) return "";
    if (result_ && id != "continue") return "";
    if (audio_ && visuals_) audio_->playEffect(visuals_->sound("select"));
    if (id == "continue") return id;
    if (id == "attack") panel_ = 1;
    else if (id == "items") panel_ = 2;
    else if (id == "back") panel_ = 0;
    else submit(id);
    syncButtons();
    return "";
}

void BattleScreen::draw(Renderer& gfx) {
    if (!catalog_ || !battle_) return;
    const ArenaView* arena = visuals_ ? visuals_->arena() : nullptr;
    const bool painted = arena && arena->image >= 0;
    if (painted) gfx.drawImage(arena->image, 0, 0, 1280, 720);
    else {
        gfx.fillGradient(0, 0, 1280, 430, rgb(120, 190, 230), rgb(214, 236, 255));
        gfx.fillEllipse(180, 390, 220, 70, rgb(90, 150, 90));
        gfx.fillEllipse(1100, 360, 260, 80, rgb(78, 140, 86));
        gfx.fillRect(0, 400, 1280, 320, rgb(62, 140, 64));
        gfx.fillRect(0, 430, 1280, 40, rgb(48, 120, 52));
        gfx.fillRect(70, 300, 18, 120, rgb(92, 58, 32));
        gfx.fillEllipse(78, 280, 46, 34, rgb(46, 120, 52));
        gfx.fillRect(1180, 250, 18, 130, rgb(92, 58, 32));
        gfx.fillEllipse(1188, 230, 50, 36, rgb(40, 110, 48));
    }

    const float playerShift = lungeActor_ == 0 ? lunge_ : recoil_;
    const float enemyShift = lungeActor_ == 1 ? lunge_ : recoil_;
    const float playerX = (arena ? arena->playerX : 320.f) + playerShift;
    const float playerY = arena ? arena->playerY : 470.f;
    const float enemyX = (arena ? arena->enemyX : 980.f) + enemyShift;
    const float enemyY = arena ? arena->enemyY : 425.f;
    const bool showPlatform = !arena || arena->platform;
    const bool showShadow = !arena || arena->shadow;
    if (showPlatform) {
        drawPlatform(gfx, playerX, playerY + 8, rgb(150, 96, 48));
        drawPlatform(gfx, enemyX, enemyY + 8, rgb(130, 84, 42));
    }
    auto drawActor = [&](int side, float x, float y, float face, Color body) {
        if (showShadow) gfx.fillEllipse(x, y + 10, 54, 16, rgb(0, 0, 0, 0.35f));
        const Chicken& sheet = side == 0 ? player_ : enemy_;
        const SpriteSet* set = visuals_ ? visuals_->actor(sheet.species, sheet.tipo, side == 0) : nullptr;
        std::string clipId = clipName_[side].empty() ? "idle" : clipName_[side];
        if (result_ && battle_) clipId = ((battle_->winner() == 0) == (side == 0)) ? "win" : "faint";
        const AnimClip* clip = set && visuals_ ? visuals_->clip(*set, clipId) : nullptr;
        const float bob = poseName_ == "defense" && lungeActor_ == side ? pose_ * 6.f : 0.f;
        const float squash = poseName_ == "debuff" && lungeActor_ == side ? 0.85f : 1.f;
        if (!set || !clip) {
            drawRooster(gfx, x, y, face, body, bob, squash, bar_[side].heal);
            return;
        }
        const int frame = animFrame(*clip, clipTime_[side], clipId == "idle" || clipId == "win");
        const float scale = visuals_->displayScale();
        const float size = static_cast<float>(set->frameH) * scale;
        if (set->sheet >= 0) {
            const int columns = std::max(1, set->columns);
            const int column = frame % columns;
            const int row = frame / columns;
            gfx.drawImage(set->sheet, x - size * 0.5f, y - size + bob, size, size * squash, 1.f,
                static_cast<float>(column * set->frameW), static_cast<float>(row * set->frameH),
                static_cast<float>(set->frameW), static_cast<float>(set->frameH), false);
            return;
        }
        const int picture = frame >= 0 && frame < static_cast<int>(set->pictures.size()) ? set->pictures[static_cast<std::size_t>(frame)] : -1;
        if (picture >= 0) {
            gfx.drawImage(picture, x - size * 0.5f, y - size + bob, size, size * squash);
            return;
        }
        drawRooster(gfx, x, y, face, body, bob, squash, bar_[side].heal);
    };
    const Color playerBody = bar_[0].heal > 0 ? rgb(255, 196, 120) : rgb(214, 78, 52);
    const Color enemyBody = bar_[1].heal > 0 ? rgb(255, 196, 120) : rgb(86, 110, 150);
    drawActor(0, playerX, playerY, 1.f, playerBody);
    drawActor(1, enemyX, enemyY, -1.f, enemyBody);
    if (visuals_) {
        const int spark = bar_[0].flash > 0 || bar_[1].flash > 0 ? visuals_->effect("hit") : -1;
        if (spark >= 0) {
            const int side = bar_[1].flash >= bar_[0].flash ? 1 : 0;
            const float x = side == 0 ? playerX : enemyX;
            const float y = side == 0 ? playerY : enemyY;
            gfx.drawImage(spark, x - 48, y - 180, 96, 96, std::min(1.f, (side == 0 ? bar_[0].flash : bar_[1].flash) / 0.35f));
        }
        if ((bar_[0].heal > 0 || bar_[1].heal > 0) && visuals_->effect("heal") >= 0) {
            const int side = bar_[0].heal >= bar_[1].heal ? 0 : 1;
            const float x = side == 0 ? playerX : enemyX;
            const float y = side == 0 ? playerY : enemyY;
            gfx.drawImage(visuals_->effect("heal"), x - 40, y - 200, 80, 80, std::min(1.f, (side == 0 ? bar_[0].heal : bar_[1].heal) / 0.6f));
        }
    }

    for (const FloatText& number : floats_) {
        const float t = number.age / number.life;
        const float rise = t < 0.15f ? t / 0.15f * 24.f : 24.f + (t - 0.15f) * 70.f;
        float alpha = 1.f;
        if (t < 0.12f) alpha = t / 0.12f;
        if (t > 0.75f) alpha = std::max(0.f, 1.f - (t - 0.75f) / 0.25f);
        Color color = number.color;
        color.a = alpha;
        const float scale = t < 0.15f ? 0.4f + 0.85f * (t / 0.15f) : 1.f;
        gfx.drawText(std::to_string(number.amount), number.x - 60, number.y - rise, 120, number.size * scale, color, number.size * scale, true, true);
    }

    gfx.fillGradient(150, 16, 980, 128, rgb(10, 10, 10, 0.95f), rgb(20, 20, 20, 0.92f), 8);
    gfx.strokeRect(150, 16, 980, 128, rgb(139, 0, 0), 2, 8);
    gfx.drawText("VS", 590, 48, 100, 50, rgb(255, 68, 68), 32, true, true);

    auto drawSide = [&](int side, float x, bool right) {
        const Chicken& sheet = side == 0 ? player_ : enemy_;
        const SideSnap& snap = shown_[side];
        const HpView& bar = bar_[side];
        const float infoX = right ? x + 70 : x + 70;
        gfx.fillRect(right ? x + 430 : x, 28, 54, 54, rgb(0, 0, 0, 0.45f), 8);
        gfx.strokeRect(right ? x + 430 : x, 28, 54, 54, rgb(139, 0, 0), 2, 8);
        gfx.drawTextEmoji("🐔", right ? x + 430 : x, 30, 54, 50, rgb(255, 255, 255), 28, true);
        const std::string name = side == 0 ? sheet.name : enemy_.name;
        gfx.drawText(name, infoX, 24, 250, 22, rgb(255, 255, 255), 16, right, true);
        const float barX = infoX;
        const float pct = bar.maxHp > 0 ? static_cast<float>(bar.hp / bar.maxHp) : 0;
        const float ghost = static_cast<float>(std::clamp(bar.ghost, 0.0, 1.0));
        gfx.fillRect(barX, 50, 210, 22, rgb(0, 0, 0, 0.75f), 3);
        gfx.strokeRect(barX, 50, 210, 22, rgb(255, 255, 255, 0.18f), 1, 3);
        const float ghostW = 210.f * ghost;
        const float fillW = 210.f * std::clamp(pct, 0.f, 1.f);
        if (!right) {
            gfx.fillRect(barX, 50, ghostW, 22, rgb(255, 255, 255), 2);
            if (bar.chunk > 0 && bar.chunkLife > 0) gfx.fillRect(barX + fillW, 50, std::max(18.f, 210.f * bar.chunk), 22, rgb(255, 230, 150), 2);
        } else {
            gfx.fillRect(barX + 210 - ghostW, 50, ghostW, 22, rgb(255, 255, 255), 2);
            if (bar.chunk > 0 && bar.chunkLife > 0) {
                const float chunkW = std::max(18.f, 210.f * bar.chunk);
                gfx.fillRect(barX + 210 - fillW - chunkW, 50, chunkW, 22, rgb(255, 230, 150), 2);
            }
        }
        Color hi = rgb(76, 175, 80);
        Color lo = rgb(46, 125, 50);
        if (pct <= 0.25f) {
            hi = rgb(229, 57, 53);
            lo = rgb(183, 28, 28);
        } else if (pct <= 0.50f) {
            hi = rgb(255, 152, 0);
            lo = rgb(230, 81, 0);
        }
        if (!right) gfx.fillGradient(barX, 50, fillW, 22, hi, lo, 2);
        else gfx.fillGradient(barX + 210 - fillW, 50, fillW, 22, hi, lo, 2);
        if (bar.flash > 0) gfx.fillRect(barX, 50, 210, 22, rgb(255, 255, 255, bar.flash / 0.35f * 0.55f), 2);
        const std::string hpText = std::to_string(static_cast<int>(bar.hp)) + "/" + std::to_string(static_cast<int>(bar.maxHp));
        gfx.drawText(hpText, barX + 220, 48, 70, 24, rgb(255, 255, 255), 12, true, true);
        const std::string level = std::string(tr("Nv. ", "Lv. ")) + std::to_string(sheet.level);
        gfx.drawText(level, infoX, 76, 70, 16, rgb(153, 153, 153), 12, false, true);
        float tagX = infoX + (right ? 140 : 74);
        for (const auto& ailment : snap.ailments) {
            const Color ink = statusColor(ailment.first);
            gfx.fillRect(tagX, 76, 52, 16, Color{ink.r, ink.g, ink.b, 0.2f}, 4);
            gfx.strokeRect(tagX, 76, 52, 16, Color{ink.r, ink.g, ink.b, 0.55f}, 1, 4);
            gfx.drawText(std::string(statusIcon(ailment.first)) + " " + std::to_string(ailment.second), tagX, 76, 52, 16, ink, 10, true, true);
            tagX += right ? -56 : 56;
        }
        const std::string identity = catalog_->typeLabel(sheet.tipo);
        gfx.drawText(identity, infoX, 94, 160, 14, rgb(153, 153, 153), 11, right, true);
        const std::string stats = "ATK " + std::to_string(static_cast<int>(snap.atk)) + "  DEF " + std::to_string(static_cast<int>(snap.def)) + "  SPD " + std::to_string(static_cast<int>(snap.spd));
        gfx.drawText(stats, infoX, 108, 250, 16, rgb(200, 200, 200), 11, right, false);
        float buffY = 28;
        const int buffs[3] = {snap.buffAtk, snap.buffDef, snap.buffSpd};
        const char* names[3] = {"ATK", "DEF", "SPD"};
        for (int i = 0; i < 3; ++i) {
            if (buffs[i] == 0) continue;
            const bool up = buffs[i] > 0;
            const Color ink = up ? rgb(46, 204, 113) : rgb(231, 76, 60);
            const float bx = right ? x : x + 360;
            gfx.fillRect(bx, buffY, 62, 18, Color{ink.r, ink.g, ink.b, 0.2f}, 4);
            gfx.strokeRect(bx, buffY, 62, 18, Color{ink.r, ink.g, ink.b, 0.5f}, 1, 4);
            gfx.drawText(std::string(names[i]) + (up ? "+" : "") + std::to_string(buffs[i]), bx, buffY, 62, 18, ink, 11, true, true);
            buffY += 22;
        }
    };
    drawSide(0, 168, false);
    drawSide(1, 620, true);

    gfx.fillRect(490, 152, 300, 34, rgb(10, 10, 10, 0.85f), 8);
    gfx.strokeRect(490, 152, 300, 34, rgb(255, 255, 255, 0.12f), 1, 8);
    if (timerOn_ && !busy_) {
        gfx.drawText(tr("¡Elige tu acción!", "Choose your action!"), 500, 152, 200, 34, rgb(255, 255, 255), 13, false, true);
        gfx.drawText(std::to_string(std::max(0, static_cast<int>(std::ceil(timer_)))), 710, 152, 60, 34, timer_ <= 5 ? rgb(255, 80, 80) : rgb(255, 216, 102), 18, true, true);
    } else {
        gfx.drawText(result_ ? tr("Combate terminado", "Battle over") : tr("Esperando al rival...", "Waiting for the foe..."), 500, 152, 280, 34, rgb(180, 180, 180), 13, true, false);
    }

    if (!shownLog_.empty()) {
        gfx.fillRect(370, 588, 540, 112, rgb(10, 10, 10, 0.9f), 8);
        gfx.strokeRect(370, 588, 540, 112, rgb(255, 255, 255, 0.1f), 1, 8);
        const int visible = 5;
        const int start = std::max(0, static_cast<int>(shownLog_.size()) - visible);
        for (int i = start; i < static_cast<int>(shownLog_.size()); ++i) {
            const BattleLog& line = shownLog_[static_cast<std::size_t>(i)];
            gfx.drawText(line.text, 382, 592.f + static_cast<float>(i - start) * 20.f, 516, 20, logColor(line.kind), line.kind == "turn" ? 11.f : 12.f, true, line.kind.find("critical") != std::string::npos);
        }
    }

    if (panel_ == 1 && !busy_) {
        gfx.fillGradient(410, 280, 460, 330, rgb(10, 10, 10, 0.96f), rgb(20, 20, 20, 0.96f), 12);
        gfx.strokeRect(410, 280, 460, 330, rgb(139, 0, 0), 2, 12);
        gfx.drawText(tr("ELEGIR HABILIDAD", "CHOOSE ABILITY"), 410, 288, 460, 24, rgb(255, 255, 255), 13, true, true);
    } else if (panel_ == 2 && !busy_) {
        const int left = std::max(0, catalog_->settings().maxItemsPerBattle - battle_->fighter(0).itemsUsed);
        gfx.fillGradient(440, 292, 400, 300, rgb(10, 10, 10, 0.96f), rgb(20, 20, 20, 0.96f), 12);
        gfx.strokeRect(440, 292, 400, 300, rgb(139, 0, 0), 2, 12);
        gfx.drawText(std::string(tr("USAR ITEM  (", "USE ITEM  (")) + std::to_string(left) + ")", 440, 300, 400, 22, rgb(255, 255, 255), 13, true, true);
    }

    if (result_) {
        gfx.fillRect(0, 0, 1280, 720, rgb(0, 0, 0, 0.35f));
        const bool won = battle_->winner() == 0;
        gfx.fillGradient(390, 250, 500, 160, rgb(10, 10, 10, 0.96f), rgb(20, 20, 20, 0.94f), 8);
        gfx.strokeRect(390, 250, 500, 160, won ? rgb(46, 204, 113) : rgb(255, 68, 68), 2, 8);
        gfx.drawText(won ? tr("HAS GANADO!", "YOU WIN!") : tr("HAS PERDIDO!", "YOU LOSE!"), 400, 270, 480, 64, won ? rgb(46, 204, 113) : rgb(255, 77, 77), 42, true, true);
        gfx.drawText(battle_->resultText(), 410, 340, 460, 40, rgb(220, 220, 220), 16, true, false);
    }
    ui_.draw(gfx);
}

}  // namespace gallimon

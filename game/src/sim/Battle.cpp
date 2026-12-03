#include "sim/Battle.hpp"

#include "data/Catalog.hpp"
#include "rng/Rng.hpp"
#include "sim/Formulas.hpp"
#include "text/Text.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>

namespace gallimon {
namespace {

std::string upperStat(const std::string& stat) {
    if (stat == "atk") return "ATK";
    if (stat == "def") return "DEF";
    if (stat == "spd") return "SPD";
    return stat;
}

std::string amountText(double value) {
    const double rounded = std::round(value);
    if (std::abs(value - rounded) < 1e-6) return std::to_string(static_cast<long long>(rounded));
    std::ostringstream text;
    text.setf(std::ios::fixed);
    text.precision(2);
    text << value;
    return text.str();
}

const char* statusLabel(const std::string& status) {
    if (status == "paralizado") return tr("Paralizado", "Paralyzed");
    if (status == "dormido") return tr("Dormido", "Asleep");
    if (status == "envenenado") return tr("Envenenado", "Poisoned");
    if (status == "sangrando") return tr("Sangrando", "Bleeding");
    if (status == "miedo") return tr("Miedo", "Afraid");
    if (status == "confusion") return tr("Confusión", "Confused");
    return nullptr;
}

std::string moveName(const Ability& ability) {
    return shown("abilities", ability.id, "label", ability.label);
}

double& statOf(Fighter& fighter, const std::string& stat) {
    if (stat == "def") return fighter.def;
    if (stat == "spd") return fighter.spd;
    return fighter.atk;
}

const char* ppKey(AbilityKind kind) {
    switch (kind) {
    case AbilityKind::Double: return "double";
    case AbilityKind::Drain: return "drain";
    case AbilityKind::Buff: return "buff";
    case AbilityKind::Debuff:
    case AbilityKind::Estado: return "debuff";
    case AbilityKind::Damage: return "damage";
    }
    return "damage";
}

Fighter makeFighter(const Catalog& catalog, const Chicken& chicken) {
    Fighter fighter;
    fighter.name = chicken.name.empty() ? tr("Gallina", "Hen") : chicken.name;
    fighter.species = chicken.species;
    fighter.tipo = chicken.tipo;
    fighter.maxHp = chicken.hp > 0 ? chicken.hp : 1;
    fighter.hp = chicken.currentHp;
    fighter.atk = chicken.atk;
    fighter.def = chicken.def;
    fighter.spd = chicken.spd;
    fighter.abilities = chicken.abilities;
    fighter.statChanges["atk"] = 0;
    fighter.statChanges["def"] = 0;
    fighter.statChanges["spd"] = 0;
    for (const std::string& id : chicken.abilities) {
        if (const Ability* ability = catalog.findAbility(id)) {
            const auto it = catalog.settings().pp.find(ppKey(ability->kind));
            fighter.pp[id] = it == catalog.settings().pp.end() ? 20 : it->second;
        } else {
            fighter.pp[id] = 20;
        }
    }
    return fighter;
}

std::string defenderTipo(const Catalog& catalog, const Fighter& fighter) {
    Chicken view;
    view.species = fighter.species;
    view.tipo = fighter.tipo;
    return chickenTipo(catalog, view);
}

}  // namespace

struct Battle::VisualArm {
    Battle* battle = nullptr;
    int hits = 0;
    const char* pose = "";
    ~VisualArm() {
        if (battle) battle->armVisual(hits, pose);
    }
};

namespace {

SideSnap snapOf(const Fighter& fighter) {
    SideSnap snap;
    snap.hp = fighter.hp;
    snap.maxHp = fighter.maxHp;
    snap.atk = fighter.atk;
    snap.def = fighter.def;
    snap.spd = fighter.spd;
    snap.buffAtk = fighter.statChanges.count("atk") ? fighter.statChanges.at("atk") : 0;
    snap.buffDef = fighter.statChanges.count("def") ? fighter.statChanges.at("def") : 0;
    snap.buffSpd = fighter.statChanges.count("spd") ? fighter.statChanges.at("spd") : 0;
    snap.pp = fighter.pp;
    const char* order[] = {"paralizado", "dormido", "envenenado", "sangrando", "miedo", "confusion"};
    for (const char* id : order) {
        const auto it = fighter.ailments.find(id);
        if (it != fighter.ailments.end() && it->second.turns > 0) snap.ailments.emplace_back(id, it->second.turns);
    }
    return snap;
}

}  // namespace

SideSnap Battle::preview(int side) const {
    if (side < 0 || side > 1) return {};
    return snapOf(side_[side]);
}

Battle::BattleSnapshot Battle::capture() const {
    BattleSnapshot shot;
    shot.round = round_;
    shot.player = side_[0];
    shot.enemy = side_[1];
    shot.player.action.clear();
    shot.enemy.action.clear();
    return shot;
}

void Battle::restore(const BattleSnapshot& shot) {
    side_[0] = shot.player;
    side_[1] = shot.enemy;
    side_[0].action.clear();
    side_[1].action.clear();
    round_ = std::max(1, shot.round);
    active_ = side_[0].hp > 0 && side_[1].hp > 0;
    winner_ = active_ ? -1 : (side_[0].hp > 0 ? 0 : 1);
    outcomeApplied_ = false;
    firstActor_ = -1;
    pendingSurrender_ = -1;
    log_.clear();
    cues_.clear();
    visualReady_ = false;
}

Battle::Battle(const Catalog& catalog, Rng& rng, const Chicken& player, const Chicken& enemy, const Trainer* trainer)
    : catalog_(catalog), rng_(rng), trainer_(trainer) {
    side_[0] = makeFighter(catalog, player);
    side_[1] = makeFighter(catalog, enemy);
    beginRound();
}

void Battle::addLog(const std::string& text, const std::string& kind, int attacker) {
    BattleLog line;
    line.text = text;
    line.kind = (attacker == 1) ? "enemy-" + kind : kind;
    log_.push_back(std::move(line));
}

void Battle::armVisual(int hits, const char* pose) {
    if (!recordCues_) {
        visualReady_ = false;
        return;
    }
    visualHits_ = hits;
    visualPose_ = pose ? pose : "";
    visualReady_ = true;
}

void Battle::commitLines(std::size_t from, BattleCue::Kind kind) {
    if (!recordCues_ || from > log_.size()) return;
    BattleCue cue;
    cue.kind = kind;
    cue.snap[0] = snapOf(side_[0]);
    cue.snap[1] = snapOf(side_[1]);
    for (std::size_t i = from; i < log_.size(); ++i) cue.lines.push_back(log_[i]);
    if (cue.lines.empty() && kind == BattleCue::Kind::Banner) return;
    cues_.push_back(std::move(cue));
}

void Battle::commitVisual(int actor) {
    if (!recordCues_ || !visualReady_) return;
    visualReady_ = false;
    BattleCue cue;
    cue.kind = BattleCue::Kind::Action;
    cue.actor = actor;
    cue.hits = visualHits_;
    cue.pose = visualPose_;
    cue.delta[0] = side_[0].hp - visualBefore_[0];
    cue.delta[1] = side_[1].hp - visualBefore_[1];
    cue.snap[0] = snapOf(side_[0]);
    cue.snap[1] = snapOf(side_[1]);
    for (std::size_t i = visualLog_; i < log_.size(); ++i) cue.lines.push_back(log_[i]);
    cues_.push_back(std::move(cue));
}

void Battle::beginRound() {
    ++round_;
    side_[0].action.clear();
    side_[1].action.clear();
}

void Battle::tryResolve() {
    if (!active_) return;
    if (side_[0].action.empty() || side_[1].action.empty()) return;
    resolveRound();
}

bool Battle::selectAbility(int side, const std::string& id) {
    if (!active_ || side < 0 || side > 1) return false;
    Fighter& fighter = side_[side];
    if (!fighter.action.empty()) return false;
    if (std::find(fighter.abilities.begin(), fighter.abilities.end(), id) == fighter.abilities.end()) return false;
    const auto pp = fighter.pp.find(id);
    if (pp == fighter.pp.end() || pp->second <= 0) return false;
    fighter.action = id;
    tryResolve();
    return true;
}

bool Battle::selectTimeout(int side) {
    if (!active_ || side < 0 || side > 1) return false;
    Fighter& fighter = side_[side];
    if (!fighter.action.empty()) return false;
    fighter.action = fighter.abilities.empty() ? "picotazo" : fighter.abilities.front();
    tryResolve();
    return true;
}

bool Battle::selectItem(int side, const std::string& item, std::map<std::string, int>& inventory) {
    if (!active_ || side < 0 || side > 1) return false;
    Fighter& fighter = side_[side];
    if (!fighter.action.empty()) return false;
    if (fighter.itemsUsed >= catalog_.settings().maxItemsPerBattle) return false;
    const BattleItem* cfg = nullptr;
    for (const BattleItem& entry : catalog_.settings().battleItems) {
        if (entry.item == item) {
            cfg = &entry;
            break;
        }
    }
    if (!cfg) return false;
    const auto owned = inventory.find(item);
    if (owned == inventory.end() || owned->second < 1) return false;
    const double beforeHp[2] = {side_[0].hp, side_[1].hp};
    const std::size_t logAt = log_.size();
    owned->second -= 1;
    ++fighter.itemsUsed;
    if (cfg->stat == "hp") {
        fighter.hp = std::min(fighter.maxHp, fighter.hp + cfg->value);
    } else if (cfg->stat == "atk" || cfg->stat == "def" || cfg->stat == "spd") {
        statOf(fighter, cfg->stat) += cfg->value;
        fighter.statChanges[cfg->stat] += cfg->value;
    }
    addLog(fighter.name + std::string(tr(" usa ", " uses ")) + shown("items", cfg->item, "label", cfg->label) + "! (" + shown("items", cfg->item, "desc", cfg->desc) + ")", "info", side);
    fighter.action = "item";
    visualBefore_[0] = beforeHp[0];
    visualBefore_[1] = beforeHp[1];
    visualLog_ = logAt;
    armVisual(0, cfg->stat == "hp" ? "heal" : "item");
    commitVisual(side);
    tryResolve();
    return true;
}

void Battle::chooseNpc(int side) {
    if (!active_ || side < 0 || side > 1) return;
    Fighter& fighter = side_[side];
    if (!fighter.action.empty()) return;
    rng_.nextInt(800, 1800);
    if (!active_ || !fighter.action.empty()) return;
    std::vector<std::string> available;
    for (const std::string& id : fighter.abilities) {
        const auto pp = fighter.pp.find(id);
        const int left = pp == fighter.pp.end() ? 1 : pp->second;
        if (left > 0) available.push_back(id);
    }
    if (available.empty()) available = fighter.abilities;
    if (available.empty()) return;
    const int index = rng_.nextInt(1, static_cast<int>(available.size()));
    fighter.action = available[static_cast<std::size_t>(index - 1)];
    tryResolve();
}

void Battle::surrender(int side) {
    if (!active_ || side < 0 || side > 1) return;
    pendingSurrender_ = side;
    finish(side == 0 ? 1 : 0);
}

bool Battle::applyOutcome(Chicken& chicken, std::map<std::string, int>& inventory) {
    if (active_ || winner_ < 0 || outcomeApplied_) return false;
    outcomeApplied_ = true;
    if (winner_ == 0) {
        chicken.wins += 1;
        chicken.xp += trainer_ ? trainer_->xpReward : 25;
        for (const BattleDrop& drop : drops_) inventory[drop.item] += drop.qty;
    } else {
        chicken.losses += 1;
    }
    chicken.currentHp = std::max(1.0, side_[0].hp);
    return true;
}

void Battle::finish(int winner) {
    if (!active_) return;
    const std::size_t logAt = log_.size();
    if (pendingSurrender_ >= 0) {
        addLog(side_[pendingSurrender_].name + std::string(tr(" se ha rendido!", " surrendered!")), "info");
        pendingSurrender_ = -1;
    }
    active_ = false;
    winner_ = winner;
    const std::string& winName = side_[winner].name;
    const std::string& loseName = side_[winner == 0 ? 1 : 0].name;
    if (trainer_) {
        if (winner == 0) resultText_ = std::string(tr("¡", "")) + winName + std::string(tr(" ha ganado contra ", " defeated ")) + trainer_->name + "!";
        else resultText_ = loseName + std::string(tr(" ha sido derrotada por ", " was defeated by ")) + trainer_->name + "...";
    } else if (winner == 0) {
        resultText_ = std::string(tr("¡", "")) + winName + std::string(tr(" ha ganado el combate!", " won the battle!"));
    } else {
        resultText_ = loseName + std::string(tr(" ha sido derrotada...", " was defeated..."));
    }
    addLog(resultText_, "info");
    if (winner == 0 && trainer_) {
        for (const Drop& drop : trainer_->drops) {
            if (rng_.nextInt(1, 100) <= drop.chance) {
                BattleDrop gained;
                gained.item = drop.item;
                gained.label = shown("items", drop.item, "label", drop.label);
                gained.qty = rng_.nextInt(drop.min, drop.max);
                drops_.push_back(gained);
            }
        }
        if (!drops_.empty()) {
            std::string text = tr("Botín: ", "Loot: ");
            for (std::size_t i = 0; i < drops_.size(); ++i) {
                if (i) text += ", ";
                text += drops_[i].label + " x" + std::to_string(drops_[i].qty);
            }
            addLog(text, "info");
        }
    }
    commitLines(logAt, BattleCue::Kind::Banner);
}

const Ability* Battle::abilityOf(const std::string& id, Ability& fallback) const {
    if (const Ability* ability = catalog_.findAbility(id)) return ability;
    if (const Ability* basic = catalog_.findAbility("picotazo")) return basic;
    fallback.kind = AbilityKind::Damage;
    fallback.label = "Ataque";
    fallback.icon = "🐦";
    fallback.tipo = "normal";
    return &fallback;
}

void Battle::consumePp(int side) {
    Fighter& fighter = side_[side];
    if (fighter.action.empty() || fighter.action == "item") return;
    const auto it = fighter.pp.find(fighter.action);
    if (it == fighter.pp.end()) return;
    it->second = std::max(0, it->second - 1);
}

void Battle::clearFear(int side) {
    Fighter& fighter = side_[side];
    const auto it = fighter.ailments.find("miedo");
    if (it == fighter.ailments.end()) return;
    fighter.atk += it->second.value;
    fighter.statChanges["atk"] += it->second.value;
    fighter.ailments.erase(it);
}

void Battle::endFear(int side) {
    const auto it = side_[side].ailments.find("miedo");
    if (it == side_[side].ailments.end()) return;
    if (it->second.hold) {
        it->second.hold = false;
        return;
    }
    it->second.turns -= 1;
    if (it->second.turns <= 0) {
        clearFear(side);
        addLog(side_[side].name + std::string(tr(" supera el Miedo.", " overcomes Fear.")), "info");
    }
}

void Battle::applyAilment(int target, int source, const Ability& ability) {
    if (!ability.hasStatus) return;
    const char* label = statusLabel(ability.status);
    if (!label) return;
    const int chance = ability.statusChance;
    if (chance <= 0 || (chance < 100 && rng_.nextInt(1, 100) > chance)) {
        addLog(side_[target].name + std::string(tr(" resiste ", " resists ")) + label + ".", "info");
        return;
    }
    const int turns = std::max(1, ability.statusTurns);
    Fighter& victim = side_[target];
    if (ability.status == "miedo") {
        const auto existing = victim.ailments.find("miedo");
        if (existing != victim.ailments.end()) {
            existing->second.turns = std::max(existing->second.turns, turns);
        } else {
            const double before = victim.atk;
            const double after = std::max(1.0, before - ability.statusValue);
            victim.atk = after;
            const int lost = static_cast<int>(std::floor(before - after + 0.0001));
            victim.statChanges["atk"] -= lost;
            Ailment fear;
            fear.turns = turns;
            fear.value = lost;
            fear.hold = target == source;
            victim.ailments["miedo"] = fear;
        }
    } else {
        Ailment row;
        row.turns = turns;
        row.value = ability.statusValue;
        victim.ailments[ability.status] = row;
    }
    const char* word = turns == 1 ? tr("turno", "turn") : tr("turnos", "turns");
    addLog(victim.name + std::string(tr(" queda ", " is ")) + label + std::string(tr(" durante ", " for ")) + std::to_string(turns) + " " + word + ".", "info");
}

TurnOpen Battle::openTurn(int side) {
    TurnOpen opened;
    Fighter& fighter = side_[side];
    for (const char* status : {"envenenado", "sangrando"}) {
        const auto it = fighter.ailments.find(status);
        if (it == fighter.ailments.end()) continue;
        const int dmg = std::max(1, static_cast<int>(std::floor(static_cast<double>(it->second.value))));
        fighter.hp = std::max(0.0, fighter.hp - dmg);
        const char* label = statusLabel(status);
        addLog(fighter.name + std::string(tr(" pierde ", " loses ")) + std::to_string(dmg) + std::string(tr(" de vida por ", " HP to ")) + (label ? label : status) + ".", "damage");
        it->second.turns -= 1;
        if (it->second.turns <= 0) {
            fighter.ailments.erase(it);
            addLog(fighter.name + std::string(tr(" ya no está ", " is no longer ")) + (label ? label : status) + ".", "info");
        }
    }
    if (fighter.hp <= 0) {
        opened.gate = TurnGate::Dead;
        return opened;
    }
    bool skipped = false;
    for (const char* status : {"paralizado", "dormido"}) {
        const auto it = fighter.ailments.find(status);
        if (it == fighter.ailments.end()) continue;
        // 0 es un valor real: en Lua solo nil cae en el 100 por defecto.
        const bool fail = rng_.nextInt(1, 100) <= it->second.value;
        it->second.turns -= 1;
        if (it->second.turns <= 0) fighter.ailments.erase(it);
        if (fail && !skipped) {
            skipped = true;
            opened.status = status;
        }
    }
    const auto confused = fighter.ailments.find("confusion");
    if (confused != fighter.ailments.end()) {
        const bool selfHit = !skipped && rng_.nextInt(1, 100) <= confused->second.value;
        confused->second.turns -= 1;
        if (confused->second.turns <= 0) fighter.ailments.erase(confused);
        if (selfHit) {
            opened.gate = TurnGate::Self;
            return opened;
        }
    }
    if (skipped) opened.gate = TurnGate::Skip;
    return opened;
}

Blow Battle::strike(const Fighter& attacker, const Fighter& defender, const Ability& ability, double percent, bool bonus, bool crit, bool critBonus) {
    const int extra = (bonus && ability.bonusDamage) ? *ability.bonusDamage : 0;
    const double base = attacker.atk + rng_.nextInt(0, 3) + extra;
    const double raw = base * defenseFactor(defender.def) * percent;
    const double mult = typeMultiplier(catalog_.settings(), abilityTipo(catalog_.settings(), ability), defenderTipo(catalog_, defender));
    const ScaledHit hit = scaledDamage(raw, mult);
    Blow blow;
    blow.multiplier = hit.multiplier;
    blow.damage = hit.damage;
    if (crit) {
        double chance = catalog_.settings().critChance;
        if (critBonus && ability.critBonus) chance += *ability.critBonus;
        blow.crit = rng_.nextUnit() < chance;
        if (blow.crit) blow.damage *= catalog_.settings().critMultiplier;
    }
    return blow;
}

void Battle::resolveAction(int attacker, int defender) {
    visualBefore_[0] = side_[0].hp;
    visualBefore_[1] = side_[1].hp;
    visualLog_ = log_.size();
    visualReady_ = false;
    VisualArm arm;
    arm.battle = this;
    const TurnOpen opened = openTurn(attacker);
    if (opened.gate == TurnGate::Dead || side_[attacker].hp <= 0) return;
    if (opened.gate == TurnGate::Skip && side_[attacker].action != "item") {
        const char* label = statusLabel(opened.status);
        addLog(side_[attacker].name + std::string(tr(" está ", " is ")) + (label ? label : tr("Paralizado", "Paralyzed")) + std::string(tr(" y no puede actuar.", " and cannot act.")), "info");
        endFear(attacker);
        return;
    }
    if (opened.gate == TurnGate::Self && side_[attacker].action != "item") {
        addLog(side_[attacker].name + std::string(tr(" está confuso y se golpea a sí mismo.", " is confused and hits itself.")), "info");
        defender = attacker;
    }
    if (side_[attacker].action == "item") {
        endFear(attacker);
        return;
    }

    Ability fallback;
    const Ability* ability = abilityOf(side_[attacker].action, fallback);
    Fighter& atk = side_[attacker];
    Fighter& def = side_[defender];
    const std::string icon = ability->icon + " ";
    const std::string move = moveName(*ability);
    const char* uses = tr(" usa ", " uses ");
    const char* dealt = tr(" por ", " for ");
    const char* damageWord = tr(" de daño!", " damage!");

    auto spend = [&](double damage) {
        def.hp = std::max(0.0, def.hp - damage);
    };

    if (ability->kind == AbilityKind::Buff) {
        if (ability->hasStat) {
            statOf(atk, ability->stat) += ability->value;
            atk.statChanges[ability->stat] += ability->value;
        }
        const double percent = ability->damagePercent.value_or(0);
        if (percent <= 0) {
            arm.pose = "defense";
            addLog(icon + atk.name + uses + move + "! (+" + std::to_string(ability->value) + " " + upperStat(ability->stat) + ")", "info", attacker);
            applyAilment(defender, attacker, *ability);
            endFear(attacker);
            return;
        }
        arm.hits = 1;
        const Blow blow = strike(atk, def, *ability, percent, false, false, false);
        spend(blow.damage);
        addLog(icon + atk.name + uses + move + dealt + amountText(blow.damage) + damageWord + typeNote(blow.multiplier) + " (+" + std::to_string(ability->value) + " " + upperStat(ability->stat) + ")", "damage", attacker);
        applyAilment(defender, attacker, *ability);
        endFear(attacker);
        return;
    }

    if (ability->kind == AbilityKind::Debuff) {
        if (ability->hasStat) {
            statOf(def, ability->stat) = std::max(1.0, statOf(def, ability->stat) - ability->value);
            def.statChanges[ability->stat] -= ability->value;
        }
        const double percent = ability->damagePercent.value_or(0.5);
        arm.pose = "debuff";
        const Blow blow = strike(atk, def, *ability, percent, true, true, false);
        spend(blow.damage);
        const std::string tail = " (-" + std::to_string(ability->value) + " " + upperStat(ability->stat) + (blow.crit ? ")" : std::string(tr(" rival)", " foe)")));
        if (blow.crit) {
            addLog(icon + std::string(tr("💥 ¡CRÍTICO! ", "💥 CRITICAL! ")) + atk.name + uses + move + dealt + amountText(blow.damage) + damageWord + typeNote(blow.multiplier) + tail, "critical", attacker);
        } else {
            addLog(icon + atk.name + uses + move + dealt + amountText(blow.damage) + damageWord + typeNote(blow.multiplier) + tail, "damage", attacker);
        }
        applyAilment(defender, attacker, *ability);
        endFear(attacker);
        return;
    }

    if (ability->kind == AbilityKind::Drain) {
        const double percent = ability->damagePercent.value_or(0.8);
        arm.hits = 1;
        const Blow blow = strike(atk, def, *ability, percent, true, true, true);
        spend(blow.damage);
        const double room = atk.maxHp - atk.hp;
        const double healed = std::min(blow.damage, room);
        atk.hp = std::min(atk.maxHp, atk.hp + blow.damage);
        const std::string body = icon + (blow.crit ? std::string(tr("💥 ¡CRÍTICO! ", "💥 CRITICAL! ")) : "") + atk.name + uses + move + dealt + amountText(blow.damage) + damageWord + typeNote(blow.multiplier) + " (+" + amountText(healed) + " HP)";
        addLog(body, blow.crit ? "critical" : "damage", attacker);
        applyAilment(defender, attacker, *ability);
        endFear(attacker);
        return;
    }

    if (ability->kind == AbilityKind::Double) {
        const double percent = ability->damagePercent.value_or(0.6);
        arm.hits = 2;
        const int extra = ability->bonusDamage ? *ability->bonusDamage : 0;
        const double raw1 = (atk.atk + rng_.nextInt(0, 3) + extra) * defenseFactor(def.def) * percent;
        const double raw2 = (atk.atk + rng_.nextInt(0, 3) + extra) * defenseFactor(def.def) * percent;
        const double mult = typeMultiplier(catalog_.settings(), abilityTipo(catalog_.settings(), *ability), defenderTipo(catalog_, def));
        double hit1 = scaledDamage(raw1, mult).damage;
        double hit2 = scaledDamage(raw2, mult).damage;
        const bool crit1 = rng_.nextUnit() < catalog_.settings().critChance;
        const bool crit2 = rng_.nextUnit() < catalog_.settings().critChance;
        if (crit1) hit1 *= catalog_.settings().critMultiplier;
        if (crit2) hit2 *= catalog_.settings().critMultiplier;
        const double total = hit1 + hit2;
        spend(total);
        const std::string critTxt = (crit1 || crit2) ? std::string(tr(" 💥¡CRÍTICO!", " 💥CRITICAL!")) : "";
        addLog(icon + atk.name + uses + move + "! " + amountText(hit1) + "+" + amountText(hit2) + " = " + amountText(total) + damageWord + typeNote(mult) + critTxt, (crit1 || crit2) ? "critical" : "damage", attacker);
        applyAilment(defender, attacker, *ability);
        endFear(attacker);
        return;
    }

    if (ability->kind == AbilityKind::Estado) {
        arm.pose = "debuff";
        const double percent = ability->damagePercent.value_or(0);
        if (percent > 0) {
            const Blow blow = strike(atk, def, *ability, percent, true, true, false);
            spend(blow.damage);
            addLog(icon + atk.name + uses + move + dealt + amountText(blow.damage) + damageWord + typeNote(blow.multiplier), "damage", attacker);
        } else {
            addLog(icon + atk.name + uses + move + "!", "info", attacker);
        }
        applyAilment(defender, attacker, *ability);
        endFear(attacker);
        return;
    }

    arm.hits = 1;
    const Blow blow = strike(atk, def, *ability, 1, true, true, true);
    spend(blow.damage);
    if (blow.crit) {
        addLog(icon + std::string(tr("💥 ¡GOLPE CRÍTICO! ", "💥 CRITICAL HIT! ")) + atk.name + uses + move + dealt + amountText(blow.damage) + damageWord + typeNote(blow.multiplier), "critical", attacker);
    } else {
        addLog(icon + atk.name + uses + move + dealt + amountText(blow.damage) + damageWord + typeNote(blow.multiplier), "damage", attacker);
    }
    applyAilment(defender, attacker, *ability);
    endFear(attacker);
}

void Battle::resolveRound() {
    const std::size_t turnAt = log_.size();
    addLog(std::string(tr("Turno ", "Turn ")) + std::to_string(round_), "turn");
    commitLines(turnAt, BattleCue::Kind::Banner);
    int first = 0;
    int second = 1;
    if (side_[0].spd > side_[1].spd) {
        first = 0;
        second = 1;
    } else if (side_[1].spd > side_[0].spd) {
        first = 1;
        second = 0;
    } else if (rng_.nextInt(1, 2) == 2) {
        first = 1;
        second = 0;
    }
    firstActor_ = first;
    resolveAction(first, second);
    consumePp(first);
    commitVisual(first);
    if (side_[second].hp <= 0) {
        finish(first);
        return;
    }
    if (side_[first].hp <= 0) {
        finish(second);
        return;
    }
    BattleCue gap;
    gap.kind = BattleCue::Kind::Gap;
    cues_.push_back(gap);
    resolveAction(second, first);
    consumePp(second);
    commitVisual(second);
    if (side_[first].hp <= 0) {
        finish(second);
        return;
    }
    if (side_[second].hp <= 0) {
        finish(first);
        return;
    }
    beginRound();
}

}  // namespace gallimon

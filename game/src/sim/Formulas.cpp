#include "sim/Formulas.hpp"

#include "data/Catalog.hpp"
#include "text/Text.hpp"

#include <cmath>
#include <sstream>

namespace gallimon {

int xpNeeded(const Settings& settings, int level) {
    return settings.baseXP + (level - 1) * settings.xpIncrement;
}

int boostFor(const Settings& settings, const std::string& stat) {
    if (stat == "hp") return settings.boostHp;
    if (stat == "atk") return settings.boostAtk;
    if (stat == "def") return settings.boostDef;
    if (stat == "spd") return settings.boostSpd;
    return 0;
}

TypeInfo typeInfo(const Settings& settings, const std::string& id) {
    for (std::size_t i = 0; i < settings.types.size(); ++i) {
        if (settings.types[i].id == id) {
            TypeInfo info = settings.types[i];
            info.known = true;
            return info;
        }
    }
    if (!settings.types.empty()) {
        TypeInfo info = settings.types.front();
        info.known = false;
        return info;
    }
    TypeInfo info;
    info.id = "normal";
    info.label = "Normal";
    info.color = "#c8c8c8";
    info.known = false;
    return info;
}

std::string abilityTipo(const Settings& settings, const Ability& ability) {
    const TypeInfo info = typeInfo(settings, ability.tipo);
    if (info.known) return info.id;
    const TypeInfo normal = typeInfo(settings, "normal");
    if (normal.known) return normal.id;
    return info.id;
}

std::string chickenTipo(const Catalog& catalog, const Chicken& chicken) {
    if (!chicken.species.empty()) {
        if (const Species* species = catalog.findSpecies(chicken.species)) {
            if (!species->tipo.empty()) return typeInfo(catalog.settings(), species->tipo).id;
        }
    }
    return typeInfo(catalog.settings(), chicken.tipo).id;
}

double typeMultiplier(const Settings& settings, const std::string& attackTipo, const std::string& defendTipo) {
    const std::string attack = typeInfo(settings, attackTipo).id;
    const std::string defend = typeInfo(settings, defendTipo).id;
    for (const TypeInfo& entry : settings.types) {
        if (entry.id != attack) continue;
        const auto it = entry.vs.find(defend);
        if (it == entry.vs.end()) return 1;
        double value = it->second;
        if (!std::isfinite(value) || value < 0) return 1;
        if (value > 10) return 10;
        return value;
    }
    return 1;
}

std::string typeNote(double multiplier) {
    if (std::abs(multiplier - 1.0) < 0.001) return "";
    if (multiplier <= 0) return std::string(tr(" ¡No le afecta!", " It has no effect!"));
    std::ostringstream text;
    if (std::abs(multiplier - std::floor(multiplier + 0.0001)) < 0.001) {
        text << static_cast<int>(std::floor(multiplier + 0.0001));
    } else {
        text.setf(std::ios::fixed);
        text.precision(2);
        text << multiplier;
        std::string raw = text.str();
        while (!raw.empty() && raw.back() == '0') raw.pop_back();
        if (!raw.empty() && raw.back() == '.') raw.pop_back();
        text.str("");
        text.clear();
        text << raw;
    }
    const std::string body = text.str();
    if (multiplier > 1) return " ¡x" + body + "!";
    return " (x" + body + ")";
}

double defenseFactor(double defense) {
    return 1.0 - (defense / (defense + 10.0));
}

ScaledHit scaledDamage(double raw, double multiplier) {
    int damage = static_cast<int>(std::floor((raw)*multiplier + 0.0001));
    if (damage < 0) damage = 0;
    if (damage < 1 && multiplier > 0) damage = 1;
    return ScaledHit{damage, multiplier};
}

bool tryLevelUp(Chicken& chicken, const Settings& settings, const std::string& stat) {
    if (stat != "hp" && stat != "atk" && stat != "def" && stat != "spd") return false;
    if (chicken.level >= settings.maxLevel) return false;
    const int needed = xpNeeded(settings, chicken.level);
    if (chicken.xp < needed) return false;
    chicken.xp -= needed;
    chicken.level += 1;
    const int boost = boostFor(settings, stat);
    if (stat == "hp") {
        chicken.hp += boost;
        chicken.currentHp += boost;
    } else if (stat == "atk") {
        chicken.atk += boost;
    } else if (stat == "def") {
        chicken.def += boost;
    } else {
        chicken.spd += boost;
    }
    return true;
}

}

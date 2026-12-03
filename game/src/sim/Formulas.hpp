#pragma once

#include "sim/Model.hpp"

#include <string>

namespace gallimon {

class Catalog;

int xpNeeded(const Settings& settings, int level);
int boostFor(const Settings& settings, const std::string& stat);

TypeInfo typeInfo(const Settings& settings, const std::string& id);
std::string abilityTipo(const Settings& settings, const Ability& ability);
std::string chickenTipo(const Catalog& catalog, const Chicken& chicken);
double typeMultiplier(const Settings& settings, const std::string& attackTipo, const std::string& defendTipo);
std::string typeNote(double multiplier);

double defenseFactor(double defense);

struct ScaledHit {
    int damage = 0;
    double multiplier = 1;
};

ScaledHit scaledDamage(double raw, double typeMultiplier);

// Sube un nivel si hay XP y elige una sola estadística. No escala el resto.
bool tryLevelUp(Chicken& chicken, const Settings& settings, const std::string& stat);

}

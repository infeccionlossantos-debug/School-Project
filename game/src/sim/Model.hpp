#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gallimon {

enum class AbilityKind { Damage, Double, Drain, Buff, Debuff, Estado };

struct Ability {
    std::string id;
    std::string label;
    std::string icon;
    std::string desc;
    AbilityKind kind = AbilityKind::Damage;
    std::string tipo;
    // nullopt es campo ausente. 0 es un cero escrito en el JSON.
    std::optional<double> damagePercent;
    std::optional<double> critBonus;
    std::optional<int> bonusDamage;
    std::string stat;
    int value = 0;
    bool hasStat = false;
    std::string status;
    int statusChance = 100;
    int statusTurns = 1;
    int statusValue = 1;
    bool hasStatus = false;
};

struct StatRange {
    int min = 0;
    int max = 0;
};

struct Species {
    std::string id;
    std::string label;
    std::string description;
    std::string tipo;
    std::string rarity;
    int weight = 1;
    bool enabled = true;
    StatRange hp;
    StatRange atk;
    StatRange def;
    StatRange spd;
    std::vector<std::string> abilityPool;
};

struct Drop {
    std::string item;
    std::string label;
    int chance = 100;
    int min = 1;
    int max = 1;
};

struct DialogueOption {
    std::string text;
    std::string action;
    int nextDialogue = 0;
};

struct DialogueNode {
    std::string npcText;
    std::vector<DialogueOption> options;
};

// Ficha permanente. El combate no escribe ATK/DEF/SPD de vuelta.
struct Chicken {
    std::string name;
    std::string species;
    std::string tipo;
    int level = 1;
    int xp = 0;
    double hp = 1;
    double currentHp = 1;
    double atk = 0;
    double def = 0;
    double spd = 0;
    int wins = 0;
    int losses = 0;
    std::vector<std::string> abilities;
    std::vector<std::string> learned;
};

struct Trainer {
    std::string id;
    std::string name;
    bool enabled = true;
    int order = 0;
    Chicken chicken;
    int xpReward = 25;
    std::vector<Drop> drops;
    std::vector<DialogueNode> dialogue;
};

struct BattleItem {
    std::string item;
    std::string label;
    std::string stat;
    int value = 1;
    std::string desc;
};

struct TypeInfo {
    std::string id;
    std::string label;
    std::string color;
    std::map<std::string, double> vs;
    bool known = false;
};

struct RarityInfo {
    std::string id;
    std::string label;
    std::string color;
};

struct DuelTiming {
    int turnTime = 30;
    int attackGap = 2000;
    int lungeHold = 500;
    int lungeGap = 140;
    double lungeDistance = 0.4;
    double lungeRecoil = 0.18;
};

struct Settings {
    double critChance = 0.10;
    double critMultiplier = 2;
    std::map<std::string, int> pp;
    DuelTiming duel;
    int maxLevel = 100;
    int baseXP = 15;
    int xpIncrement = 20;
    int boostHp = 5;
    int boostAtk = 2;
    int boostDef = 2;
    int boostSpd = 2;
    int healAmount = 9999;
    int maxNameLength = 12;
    int maxItemsPerBattle = 3;
    int abilitiesPerChicken = 3;
    std::string healItem = "gallimon_inyeccion_vida";
    std::vector<TypeInfo> types;
    std::vector<RarityInfo> rarities;
    std::vector<BattleItem> battleItems;
    std::string source = "config";
};

struct CampaignProgress {
    bool active = false;
    int cleared = 0;
    bool complete = false;
};

struct Profile {
    Chicken chicken;
    std::map<std::string, int> items;
    bool hasChicken = false;
    CampaignProgress campaign;
};

}

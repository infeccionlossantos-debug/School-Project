#include "data/Catalog.hpp"

#include "json/Json.hpp"
#include "rng/Rng.hpp"
#include "sim/Formulas.hpp"
#include "text/Text.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace gallimon {
namespace {

std::string trim(std::string text) {
    std::size_t begin = 0;
    while (begin < text.size() && (text[begin] == ' ' || text[begin] == '\t')) ++begin;
    std::size_t end = text.size();
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t')) --end;
    return text.substr(begin, end - begin);
}

double roundPlaces(double value, int places) {
    const double scale = std::pow(10.0, places);
    return std::floor(value * scale + 0.5) / scale;
}

double clampNum(double value, double min, double max, double fallback, int places) {
    if (!std::isfinite(value)) value = fallback;
    if (value < min) value = min;
    if (value > max) value = max;
    if (places == 0) return std::floor(value);
    return roundPlaces(value, places);
}

double numOr(const Json& object, const char* key, double fallback) {
    if (auto value = object.optionalNumber(key)) return *value;
    return fallback;
}

int floorNum(double value) { return static_cast<int>(std::floor(value)); }

bool validId(const std::string& id) {
    if (id.size() < 2 || id.size() > 40) return false;
    for (char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    return true;
}

AbilityKind kindFrom(const std::string& name) {
    if (name == "double") return AbilityKind::Double;
    if (name == "drain") return AbilityKind::Drain;
    if (name == "buff") return AbilityKind::Buff;
    if (name == "debuff") return AbilityKind::Debuff;
    if (name == "estado") return AbilityKind::Estado;
    return AbilityKind::Damage;
}

std::string statusMode(const std::string& status) {
    if (status == "paralizado" || status == "dormido") return "skip";
    if (status == "envenenado" || status == "sangrando") return "dot";
    if (status == "miedo") return "atk";
    if (status == "confusion") return "self";
    return "";
}

void readStatus(Ability& ability, const Json& raw, bool required) {
    std::string status = raw.textOr("status", "");
    status = trim(status);
    if (status == "none") status.clear();
    if (status.empty()) {
        if (!required) return;
        status = "paralizado";
    }
    if (statusMode(status).empty()) {
        if (!required) return;
        status = "paralizado";
    }
    ability.hasStatus = true;
    ability.status = status;
    ability.statusChance = floorNum(clampNum(numOr(raw, "statusChance", 100), 0, 100, 100, 0));
    ability.statusTurns = floorNum(clampNum(numOr(raw, "statusTurns", 1), 1, 10, 1, 0));
    const std::string mode = statusMode(status);
    if (mode == "dot" || mode == "atk") {
        const double fallback = mode == "dot" ? 8 : 5;
        ability.statusValue = floorNum(clampNum(numOr(raw, "statusValue", fallback), 1, 999, fallback, 0));
    } else {
        ability.statusValue = floorNum(clampNum(numOr(raw, "statusValue", 100), 1, 100, 100, 0));
    }
}

Ability normalizeAbility(const std::string& id, const Json& raw, const Settings& settings) {
    Ability ability;
    ability.id = id;
    ability.label = trim(raw.textOr("label", ""));
    if (ability.label.empty()) ability.label = id;
    ability.icon = trim(raw.textOr("icon", ""));
    if (ability.icon.empty()) ability.icon = "🐦";
    ability.desc = trim(raw.textOr("desc", ""));
    std::string kind = trim(raw.textOr("type", ""));
    if (kind != "damage" && kind != "double" && kind != "drain" && kind != "buff" &&
        kind != "debuff" && kind != "estado") {
        kind = "damage";
    }
    ability.kind = kindFrom(kind);
    ability.tipo = typeInfo(settings, raw.textOr("tipo", "")).id;
    const TypeInfo written = typeInfo(settings, raw.textOr("tipo", ""));
    if (!written.known) {
        const TypeInfo normal = typeInfo(settings, "normal");
        ability.tipo = normal.known ? normal.id : written.id;
    } else {
        ability.tipo = written.id;
    }

    auto keepBonus = [&](int bonus) {
        if (bonus != 0) ability.bonusDamage = bonus;
    };
    auto keepCrit = [&](double crit) {
        if (crit != 0) ability.critBonus = crit;
    };

    if (ability.kind == AbilityKind::Damage) {
        keepCrit(clampNum(numOr(raw, "critBonus", 0), 0, 1, 0, 4));
        keepBonus(floorNum(clampNum(numOr(raw, "bonusDamage", 0), 0, 500, 0, 0)));
    } else if (ability.kind == AbilityKind::Double) {
        ability.damagePercent = clampNum(numOr(raw, "damagePercent", 0.6), 0.05, 3, 0.6, 4);
        keepBonus(floorNum(clampNum(numOr(raw, "bonusDamage", 0), 0, 500, 0, 0)));
    } else if (ability.kind == AbilityKind::Drain) {
        ability.damagePercent = clampNum(numOr(raw, "damagePercent", 0.8), 0.05, 3, 0.8, 4);
        keepCrit(clampNum(numOr(raw, "critBonus", 0), 0, 1, 0, 4));
        keepBonus(floorNum(clampNum(numOr(raw, "bonusDamage", 0), 0, 500, 0, 0)));
    } else if (ability.kind == AbilityKind::Buff || ability.kind == AbilityKind::Debuff) {
        std::string stat = trim(raw.textOr("stat", ""));
        if (stat != "atk" && stat != "def" && stat != "spd") stat = "atk";
        ability.stat = stat;
        ability.hasStat = true;
        ability.value = floorNum(clampNum(numOr(raw, "value", 3), 1, 999, 3, 0));
        if (raw.contains("damagePercent") && raw.find("damagePercent") && raw.find("damagePercent")->isNumber()) {
            ability.damagePercent = clampNum(raw.find("damagePercent")->number(), 0, 3, 0, 4);
        }
        if (ability.kind == AbilityKind::Debuff) {
            keepBonus(floorNum(clampNum(numOr(raw, "bonusDamage", 0), 0, 500, 0, 0)));
        }
    } else if (ability.kind == AbilityKind::Estado) {
        readStatus(ability, raw, true);
        if (raw.contains("damagePercent") && raw.find("damagePercent") && raw.find("damagePercent")->isNumber()) {
            ability.damagePercent = clampNum(raw.find("damagePercent")->number(), 0, 3, 0, 4);
        }
        keepBonus(floorNum(clampNum(numOr(raw, "bonusDamage", 0), 0, 500, 0, 0)));
    }
    if (ability.kind != AbilityKind::Estado) readStatus(ability, raw, false);
    return ability;
}

Settings fallbackSettings() {
    Settings settings;
    settings.source = "config";
    settings.critChance = 0.10;
    settings.critMultiplier = 2;
    settings.pp = {{"damage", 20}, {"double", 5}, {"drain", 10}, {"debuff", 20}, {"buff", 20}};
    settings.duel = DuelTiming{};
    settings.maxLevel = 100;
    settings.baseXP = 15;
    settings.xpIncrement = 20;
    settings.boostHp = 5;
    settings.boostAtk = 2;
    settings.boostDef = 2;
    settings.boostSpd = 2;
    settings.healAmount = 9999;
    settings.maxNameLength = 12;
    settings.maxItemsPerBattle = 3;
    settings.abilitiesPerChicken = 3;
    settings.healItem = "gallimon_inyeccion_vida";
    const char* ids[] = {"agua", "fuego", "roca", "normal", "sombra", "luz"};
    const char* labels[] = {"Agua", "Fuego", "Roca", "Normal", "Sombra", "Luz"};
    for (int i = 0; i < 6; ++i) {
        TypeInfo type;
        type.id = ids[i];
        type.label = labels[i];
        type.known = true;
        settings.types.push_back(type);
    }
    const char* rarities[] = {"common", "uncommon", "rare", "epic", "legendary"};
    const char* rarityLabels[] = {"Común", "Poco Común", "Rara", "Épica", "Legendaria"};
    for (int i = 0; i < 5; ++i) {
        RarityInfo rarity;
        rarity.id = rarities[i];
        rarity.label = rarityLabels[i];
        settings.rarities.push_back(rarity);
    }
    return settings;
}

Settings normalizeSettings(const Json& raw, const Settings& defaults) {
    Settings settings = defaults;
    settings.source = "file";
    const Json* general = raw.find("general");
    const Json* combat = raw.find("combat");
    const Json* level = raw.find("level");
    const Json empty = Json::makeObject();
    const Json& g = general ? *general : empty;
    const Json& c = combat ? *combat : empty;
    const Json& l = level ? *level : empty;

    settings.healAmount = floorNum(clampNum(numOr(g, "healAmount", defaults.healAmount), 1, 99999, defaults.healAmount, 0));
    settings.maxNameLength = floorNum(clampNum(numOr(g, "maxNameLength", defaults.maxNameLength), 1, 24, defaults.maxNameLength, 0));
    settings.maxItemsPerBattle = floorNum(clampNum(numOr(g, "maxItemsPerBattle", defaults.maxItemsPerBattle), 0, 20, defaults.maxItemsPerBattle, 0));
    settings.abilitiesPerChicken = floorNum(clampNum(numOr(g, "abilitiesPerChicken", defaults.abilitiesPerChicken), 1, 6, defaults.abilitiesPerChicken, 0));
    if (auto item = g.optionalString("healItem")) settings.healItem = trim(*item);

    settings.critChance = clampNum(numOr(c, "critChance", defaults.critChance), 0, 1, defaults.critChance, 4);
    settings.critMultiplier = clampNum(numOr(c, "critMultiplier", defaults.critMultiplier), 1, 10, defaults.critMultiplier, 2);
    if (const Json* pp = c.find("pp")) {
        const char* keys[] = {"damage", "double", "drain", "debuff", "buff"};
        for (const char* key : keys) {
            const int fallback = defaults.pp.count(key) ? defaults.pp.at(key) : 20;
            settings.pp[key] = floorNum(clampNum(numOr(*pp, key, fallback), 1, 99, fallback, 0));
        }
    }
    if (const Json* duel = c.find("duel")) {
        settings.duel.turnTime = floorNum(clampNum(numOr(*duel, "TurnTime", defaults.duel.turnTime), 5, 180, defaults.duel.turnTime, 0));
        settings.duel.attackGap = floorNum(clampNum(numOr(*duel, "AttackGap", defaults.duel.attackGap), 0, 15000, defaults.duel.attackGap, 0));
        settings.duel.lungeHold = floorNum(clampNum(numOr(*duel, "LungeHold", defaults.duel.lungeHold), 0, 8000, defaults.duel.lungeHold, 0));
        settings.duel.lungeGap = floorNum(clampNum(numOr(*duel, "LungeGap", defaults.duel.lungeGap), 0, 8000, defaults.duel.lungeGap, 0));
        settings.duel.lungeDistance = clampNum(numOr(*duel, "LungeDistance", defaults.duel.lungeDistance), 0, 8, defaults.duel.lungeDistance, 2);
        settings.duel.lungeRecoil = clampNum(numOr(*duel, "LungeRecoil", defaults.duel.lungeRecoil), 0, 8, defaults.duel.lungeRecoil, 2);
    }
    if (const Json* boost = l.find("statBoost")) {
        settings.boostHp = floorNum(clampNum(numOr(*boost, "hp", defaults.boostHp), 0, 100, defaults.boostHp, 0));
        settings.boostAtk = floorNum(clampNum(numOr(*boost, "atk", defaults.boostAtk), 0, 100, defaults.boostAtk, 0));
        settings.boostDef = floorNum(clampNum(numOr(*boost, "def", defaults.boostDef), 0, 100, defaults.boostDef, 0));
        settings.boostSpd = floorNum(clampNum(numOr(*boost, "spd", defaults.boostSpd), 0, 100, defaults.boostSpd, 0));
    }
    settings.maxLevel = floorNum(clampNum(numOr(l, "maxLevel", defaults.maxLevel), 1, 200, defaults.maxLevel, 0));
    settings.baseXP = floorNum(clampNum(numOr(l, "baseXP", defaults.baseXP), 1, 99999, defaults.baseXP, 0));
    settings.xpIncrement = floorNum(clampNum(numOr(l, "xpIncrement", defaults.xpIncrement), 0, 99999, defaults.xpIncrement, 0));

    if (const Json* types = raw.find("types"); types && types->isArray() && !types->array().empty()) {
        settings.types.clear();
        for (const Json& entry : types->array()) {
            if (!entry.isObject()) continue;
            TypeInfo type;
            type.id = trim(entry.textOr("id", ""));
            type.label = trim(entry.textOr("label", type.id));
            type.color = entry.textOr("color", "#c8c8c8");
            type.known = true;
            if (const Json* vs = entry.find("vs"); vs && vs->isObject()) {
                for (const auto& [other, mult] : vs->object()) {
                    if (!mult.isNumber()) continue;
                    if (other == type.id) continue;
                    type.vs[other] = clampNum(mult.number(), 0, 10, 1, 2);
                }
            }
            if (!type.id.empty()) settings.types.push_back(std::move(type));
        }
    }

    if (const Json* rarities = raw.find("rarities"); rarities && rarities->isArray()) {
        settings.rarities.clear();
        for (const Json& entry : rarities->array()) {
            if (!entry.isObject()) continue;
            RarityInfo rarity;
            rarity.id = trim(entry.textOr("id", ""));
            rarity.label = trim(entry.textOr("label", rarity.id));
            rarity.color = entry.textOr("color", "#b0b0b0");
            if (!rarity.id.empty()) settings.rarities.push_back(std::move(rarity));
        }
    }

    settings.battleItems.clear();
    if (const Json* items = raw.find("battleItems"); items && items->isArray()) {
        for (const Json& entry : items->array()) {
            if (!entry.isObject()) continue;
            BattleItem item;
            item.item = trim(entry.textOr("item", ""));
            item.label = entry.textOr("label", item.item);
            item.stat = trim(entry.textOr("stat", ""));
            item.desc = entry.textOr("desc", "");
            item.value = floorNum(clampNum(numOr(entry, "value", 1), 1, 9999, 1, 0));
            if (item.item.empty()) continue;
            if (item.stat != "hp" && item.stat != "atk" && item.stat != "def" && item.stat != "spd") continue;
            settings.battleItems.push_back(std::move(item));
        }
    }
    return settings;
}

StatRange rangeOf(const Json* stats, const char* key, int fallbackMin, int fallbackMax) {
    StatRange range{fallbackMin, fallbackMax};
    if (!stats) return range;
    const Json* value = stats->find(key);
    if (!value) return range;
    if (value->isArray() && value->array().size() >= 2 && value->array()[0].isNumber() && value->array()[1].isNumber()) {
        range.min = floorNum(value->array()[0].number());
        range.max = floorNum(value->array()[1].number());
    } else if (value->isNumber()) {
        range.min = range.max = floorNum(value->number());
    }
    if (range.max < range.min) std::swap(range.min, range.max);
    return range;
}

Species normalizeSpecies(const std::string& id, const Json& raw, const Settings& settings) {
    Species species;
    species.id = id;
    species.label = raw.textOr("label", id);
    species.description = raw.textOr("description", "");
    species.tipo = typeInfo(settings, raw.textOr("tipo", "")).id;
    species.rarity = raw.textOr("rarity", "common");
    species.weight = std::max(0, floorNum(numOr(raw, "weight", 1)));
    if (auto enabled = raw.optionalBool("enabled")) species.enabled = *enabled;
    const Json* stats = raw.find("baseStats");
    species.hp = rangeOf(stats, "hp", 40, 60);
    species.atk = rangeOf(stats, "atk", 6, 10);
    species.def = rangeOf(stats, "def", 4, 8);
    species.spd = rangeOf(stats, "spd", 4, 8);
    if (const Json* pool = raw.find("abilityPool"); pool && pool->isArray()) {
        for (const Json& entry : pool->array()) {
            if (!entry.isString() || entry.string().empty()) continue;
            if (std::find(species.abilityPool.begin(), species.abilityPool.end(), entry.string()) == species.abilityPool.end()) {
                species.abilityPool.push_back(entry.string());
            }
        }
    }
    return species;
}

Trainer normalizeTrainer(const std::string& id, const Json& raw, const Settings& settings, int order) {
    Trainer trainer;
    trainer.id = id;
    trainer.name = raw.textOr("name", id);
    trainer.order = floorNum(numOr(raw, "order", order));
    if (auto enabled = raw.optionalBool("enabled")) trainer.enabled = *enabled;
    trainer.xpReward = std::max(0, floorNum(numOr(raw, "xpReward", 25)));
    const Json* chicken = raw.find("chicken");
    const Json empty = Json::makeObject();
    const Json& ch = chicken ? *chicken : empty;
    trainer.chicken.name = ch.textOr("chickenName", tr("Gallo", "Rooster"));
    if (auto species = ch.optionalString("species")) {
        const std::string trimmed = trim(*species);
        if (!trimmed.empty()) trainer.chicken.species = trimmed;
    }
    trainer.chicken.tipo = typeInfo(settings, ch.textOr("tipo", "")).id;
    trainer.chicken.level = std::max(1, floorNum(numOr(ch, "level", 1)));
    trainer.chicken.hp = std::max(1, floorNum(numOr(ch, "hp", 80)));
    trainer.chicken.atk = std::max(0, floorNum(numOr(ch, "atk", 5)));
    trainer.chicken.def = std::max(0, floorNum(numOr(ch, "def", 5)));
    trainer.chicken.spd = std::max(0, floorNum(numOr(ch, "spd", 5)));
    trainer.chicken.currentHp = trainer.chicken.hp;
    if (const Json* abilities = ch.find("abilities"); abilities && abilities->isArray()) {
        for (const Json& entry : abilities->array()) {
            if (entry.isString() && !entry.string().empty()) trainer.chicken.abilities.push_back(entry.string());
        }
    }
    trainer.chicken.learned = trainer.chicken.abilities;
    if (const Json* drops = raw.find("drops"); drops && drops->isArray()) {
        for (const Json& entry : drops->array()) {
            if (!entry.isObject()) continue;
            Drop drop;
            drop.item = trim(entry.textOr("item", ""));
            if (drop.item.empty()) continue;
            drop.label = entry.textOr("label", drop.item);
            drop.min = std::max(1, floorNum(numOr(entry, "min", 1)));
            drop.max = std::max(drop.min, floorNum(numOr(entry, "max", drop.min)));
            drop.chance = std::max(0, std::min(100, floorNum(numOr(entry, "chance", 100))));
            trainer.drops.push_back(std::move(drop));
        }
    }
    if (const Json* dialogue = raw.find("dialogue"); dialogue && dialogue->isArray()) {
        for (const Json& node : dialogue->array()) {
            if (!node.isObject()) continue;
            DialogueNode row;
            row.npcText = node.textOr("npcText", "");
            if (const Json* options = node.find("options"); options && options->isArray()) {
                for (const Json& opt : options->array()) {
                    if (!opt.isObject()) continue;
                    DialogueOption choice;
                    choice.text = opt.textOr("text", "");
                    const std::string action = opt.textOr("action", "");
                    if (action == "fight" || action == "close") {
                        choice.action = action;
                    } else if (opt.contains("nextDialogue") && opt.find("nextDialogue")->isNumber()) {
                        choice.action = "next";
                        choice.nextDialogue = floorNum(opt.find("nextDialogue")->number());
                    } else {
                        choice.action = "close";
                    }
                    row.options.push_back(std::move(choice));
                }
            }
            trainer.dialogue.push_back(std::move(row));
        }
    }
    return trainer;
}

std::vector<std::string> indexIds(const Json& index, std::vector<std::string>& deleted) {
    std::vector<std::string> ids;
    if (const Json* list = index.find("deleted"); list && list->isArray()) {
        for (const Json& entry : list->array()) {
            if (entry.isString()) deleted.push_back(entry.string());
        }
    }
    if (const Json* list = index.find("ids"); list && list->isArray()) {
        for (const Json& entry : list->array()) {
            if (entry.isString()) ids.push_back(entry.string());
        }
    }
    return ids;
}

bool isDeleted(const std::vector<std::string>& deleted, const std::string& id) {
    return std::find(deleted.begin(), deleted.end(), id) != deleted.end();
}

}  // namespace

std::string Catalog::load(const std::string& root) {
    try {
        const std::filesystem::path base(root);
        settings_ = fallbackSettings();
        const auto settingsPath = base / "settings.json";
        if (std::filesystem::exists(settingsPath)) {
            settings_ = normalizeSettings(Json::loadFile(settingsPath.string()), settings_);
        }
        abilities_.clear();
        abilityOrder_.clear();
        species_.clear();
        speciesOrder_.clear();
        trainers_.clear();

        std::vector<std::string> deletedAbilities;
        const Json abilityIndex = Json::loadFile((base / "abilities" / "_index.json").string());
        for (const std::string& id : indexIds(abilityIndex, deletedAbilities)) {
            if (isDeleted(deletedAbilities, id) || !validId(id)) continue;
            const Json file = Json::loadFile((base / "abilities" / (id + ".json")).string());
            if (file.isObject() && file.contains("deleted")) continue;
            abilities_[id] = normalizeAbility(id, file, settings_);
            abilityOrder_.push_back(id);
        }

        std::vector<std::string> deletedSpecies;
        const Json speciesIndex = Json::loadFile((base / "species" / "_index.json").string());
        for (const std::string& id : indexIds(speciesIndex, deletedSpecies)) {
            if (isDeleted(deletedSpecies, id)) continue;
            const Json file = Json::loadFile((base / "species" / (id + ".json")).string());
            if (file.isObject() && file.contains("deleted")) continue;
            species_[id] = normalizeSpecies(id, file, settings_);
            speciesOrder_.push_back(id);
        }

        std::vector<std::string> deletedTrainers;
        const Json trainerIndex = Json::loadFile((base / "retadores" / "_index.json").string());
        int order = 0;
        for (const std::string& id : indexIds(trainerIndex, deletedTrainers)) {
            ++order;
            if (isDeleted(deletedTrainers, id)) continue;
            const Json file = Json::loadFile((base / "retadores" / (id + ".json")).string());
            if (file.isObject() && file.contains("deleted")) continue;
            trainers_.push_back(normalizeTrainer(id, file, settings_, order));
        }
        if (abilities_.empty() || species_.empty() || trainers_.empty()) {
            return tr("El catálogo cargó vacío.", "The catalog loaded empty.");
        }
        return "";
    } catch (const std::exception& ex) {
        return ex.what();
    }
}

const Ability* Catalog::findAbility(const std::string& id) const {
    const auto it = abilities_.find(id);
    return it == abilities_.end() ? nullptr : &it->second;
}

const Species* Catalog::findSpecies(const std::string& id) const {
    const auto it = species_.find(id);
    return it == species_.end() ? nullptr : &it->second;
}

const Trainer* Catalog::findTrainer(const std::string& id) const {
    for (const Trainer& trainer : trainers_) {
        if (trainer.id == id) return &trainer;
    }
    return nullptr;
}

void Catalog::addAbility(Ability ability) {
    const std::string id = ability.id;
    abilities_[id] = std::move(ability);
    if (std::find(abilityOrder_.begin(), abilityOrder_.end(), id) == abilityOrder_.end()) {
        abilityOrder_.push_back(id);
    }
}

std::string Catalog::rarityLabel(const std::string& id) const {
    std::string fallback = id;
    for (const RarityInfo& rarity : settings_.rarities) {
        if (rarity.id == id) fallback = rarity.label;
    }
    return shown("rarities", id, "label", fallback);
}

std::string Catalog::typeLabel(const std::string& id) const {
    return shown("types", id, "label", typeInfo(settings_, id).label);
}

Chicken Catalog::generate(const std::string& speciesId, Rng& rng) const {
    const Species* species = findSpecies(speciesId);
    if (!species) return {};
    Chicken chicken;
    chicken.species = species->id;
    chicken.tipo = species->tipo;
    chicken.level = 1;
    chicken.xp = 0;
    chicken.name = tr("Sin nombre", "Unnamed");
    chicken.hp = rng.nextInt(species->hp.min, species->hp.max);
    chicken.currentHp = chicken.hp;
    chicken.atk = rng.nextInt(species->atk.min, species->atk.max);
    chicken.def = rng.nextInt(species->def.min, species->def.max);
    chicken.spd = rng.nextInt(species->spd.min, species->spd.max);
    std::vector<std::string> pool = species->abilityPool;
    const int count = std::min(settings_.abilitiesPerChicken, static_cast<int>(pool.size()));
    for (int i = 0; i < count; ++i) {
        const int index = rng.nextInt(1, static_cast<int>(pool.size()));
        chicken.abilities.push_back(pool[static_cast<std::size_t>(index - 1)]);
        pool.erase(pool.begin() + (index - 1));
    }
    chicken.learned = chicken.abilities;
    return chicken;
}

Chicken Catalog::generateRandom(Rng& rng) const {
    int total = 0;
    for (const std::string& id : speciesOrder_) {
        const Species& species = species_.at(id);
        if (species.enabled && species.weight > 0) total += species.weight;
    }
    if (total <= 0) {
        for (const std::string& id : speciesOrder_) {
            if (species_.at(id).enabled) return generate(id, rng);
        }
        return {};
    }
    int roll = rng.nextInt(1, total);
    for (const std::string& id : speciesOrder_) {
        const Species& species = species_.at(id);
        if (!species.enabled || species.weight <= 0) continue;
        roll -= species.weight;
        if (roll <= 0) return generate(id, rng);
    }
    return generate(speciesOrder_.front(), rng);
}

}  // namespace gallimon

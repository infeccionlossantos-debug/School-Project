#include "save/Slots.hpp"

#include "data/Catalog.hpp"
#include "text/Text.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>

namespace gallimon {
namespace {

std::string nowStamp() {
    const std::time_t clock = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
    localtime_s(&local, &clock);
    char text[32];
    std::snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min);
    return text;
}

std::filesystem::path slotPath(const std::filesystem::path& dir, const std::string& id) {
    return dir / ("slot-" + id + ".json");
}

Json fighterJson(const Fighter& fighter) {
    Json json = Json::makeObject();
    json["name"] = Json::str(fighter.name);
    json["species"] = Json::str(fighter.species);
    json["tipo"] = Json::str(fighter.tipo);
    json["maxHp"] = Json::makeNumber(fighter.maxHp);
    json["hp"] = Json::makeNumber(fighter.hp);
    json["atk"] = Json::makeNumber(fighter.atk);
    json["def"] = Json::makeNumber(fighter.def);
    json["spd"] = Json::makeNumber(fighter.spd);
    json["itemsUsed"] = Json::makeNumber(fighter.itemsUsed);
    Json abilities = Json::makeArray();
    for (const std::string& id : fighter.abilities) abilities.push(Json::str(id));
    json["abilities"] = std::move(abilities);
    Json pp = Json::makeObject();
    for (const auto& [id, left] : fighter.pp) pp[id] = Json::makeNumber(left);
    json["pp"] = std::move(pp);
    Json changes = Json::makeObject();
    for (const auto& [stat, value] : fighter.statChanges) changes[stat] = Json::makeNumber(value);
    json["statChanges"] = std::move(changes);
    Json ailments = Json::makeArray();
    for (const auto& [id, ailment] : fighter.ailments) {
        Json entry = Json::makeObject();
        entry["id"] = Json::str(id);
        entry["turns"] = Json::makeNumber(ailment.turns);
        entry["value"] = Json::makeNumber(ailment.value);
        entry["hold"] = Json::makeBool(ailment.hold);
        ailments.push(std::move(entry));
    }
    json["ailments"] = std::move(ailments);
    return json;
}

Fighter fighterFrom(const Json& json) {
    Fighter fighter;
    fighter.name = json.textOr("name", "");
    fighter.species = json.textOr("species", "");
    fighter.tipo = json.textOr("tipo", "normal");
    fighter.maxHp = json.numberOr("maxHp", 1);
    fighter.hp = json.numberOr("hp", fighter.maxHp);
    fighter.atk = json.numberOr("atk", 0);
    fighter.def = json.numberOr("def", 0);
    fighter.spd = json.numberOr("spd", 0);
    fighter.itemsUsed = static_cast<int>(json.numberOr("itemsUsed", 0));
    if (const Json* abilities = json.find("abilities"); abilities && abilities->isArray()) {
        for (const Json& id : abilities->array()) {
            if (id.isString()) fighter.abilities.push_back(id.string());
        }
    }
    if (const Json* pp = json.find("pp"); pp && pp->isObject()) {
        for (const auto& [id, left] : pp->object()) {
            if (left.isNumber()) fighter.pp[id] = static_cast<int>(left.number());
        }
    }
    if (const Json* changes = json.find("statChanges"); changes && changes->isObject()) {
        for (const auto& [stat, value] : changes->object()) {
            if (value.isNumber()) fighter.statChanges[stat] = static_cast<int>(value.number());
        }
    }
    if (const Json* ailments = json.find("ailments"); ailments && ailments->isArray()) {
        for (const Json& entry : ailments->array()) {
            if (!entry.isObject()) continue;
            Ailment ailment;
            ailment.turns = static_cast<int>(entry.numberOr("turns", 0));
            ailment.value = static_cast<int>(entry.numberOr("value", 0));
            ailment.hold = entry.optionalBool("hold").value_or(false);
            fighter.ailments[entry.textOr("id", "")] = ailment;
        }
    }
    return fighter;
}

std::string writeAtomic(const std::filesystem::path& file, const Json& json) {
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path());
    std::error_code error;
    if (std::filesystem::is_regular_file(file, error)) {
        std::filesystem::copy_file(file, file.string() + ".bak", std::filesystem::copy_options::overwrite_existing, error);
        if (error) return tr("No se pudo copiar el guardado anterior", "The previous save could not be copied");
    }
    const std::filesystem::path temp = file.string() + ".tmp";
    json.saveFile(temp.string());
    std::error_code copied;
    std::filesystem::copy_file(temp, file, std::filesystem::copy_options::overwrite_existing, copied);
    std::error_code removed;
    std::filesystem::remove(temp, removed);
    if (copied) return std::string(tr("No se pudo guardar ", "Could not save ")) + file.string();
    return "";
}

SaveGame readGame(const Json& json, const Catalog& catalog) {
    SaveGame game;
    game.id = json.textOr("id", "");
    game.name = json.textOr("name", "Partida");
    game.playSeconds = json.numberOr("playSeconds", 0);
    game.updated = json.textOr("updated", "");
    game.trainer = json.textOr("trainer", "");
    game.fightIndex = static_cast<int>(json.numberOr("fightIndex", 0));
    game.timer = json.numberOr("timer", 30);
    try {
        game.rng = json.contains("rng") ? std::stoull(json.textOr("rng", "0")) : 0;
    } catch (const std::exception&) {
        game.rng = 0;
    }
    if (const Json* profile = json.find("profile"); profile && profile->isObject()) {
        profileFromJson(game.profile, *profile, catalog);
    }
    if (const Json* battle = json.find("battle"); battle && battle->isObject()) {
        game.hasBattle = true;
        game.battle.round = static_cast<int>(battle->numberOr("round", 1));
        if (const Json* player = battle->find("player"); player && player->isObject()) game.battle.player = fighterFrom(*player);
        if (const Json* enemy = battle->find("enemy"); enemy && enemy->isObject()) game.battle.enemy = fighterFrom(*enemy);
    }
    return game;
}

}  // namespace

std::string formatPlayTime(double seconds) {
    int total = static_cast<int>(seconds);
    if (total < 0) total = 0;
    const int hours = total / 3600;
    const int minutes = (total % 3600) / 60;
    const int secs = total % 60;
    if (hours > 0) return std::to_string(hours) + " h " + std::to_string(minutes) + " min";
    if (minutes > 0) return std::to_string(minutes) + " min " + std::to_string(secs) + " s";
    return std::to_string(secs) + " s";
}

std::string listSaves(const std::filesystem::path& dir, std::vector<SaveGame>& out, const Catalog& catalog) {
    out.clear();
    std::error_code error;
    if (!std::filesystem::is_directory(dir, error)) return "";
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(dir, error)) {
        if (error) return error.message();
        const std::filesystem::path path = entry.path();
        if (path.extension() != ".json") continue;
        const std::string filename = path.filename().string();
        if (filename.rfind("slot-", 0) != 0) continue;
        try {
            out.push_back(readGame(Json::loadFile(path.string()), catalog));
        } catch (const std::exception&) {
            SaveGame broken;
            broken.id = filename.substr(5, filename.size() - 10);
            const std::filesystem::path backup = path.string() + ".bak";
            try {
                out.push_back(readGame(Json::loadFile(backup.string()), catalog));
                continue;
            } catch (const std::exception&) {
            }
            broken.name = tr("Partida dañada", "Damaged game");
            out.push_back(std::move(broken));
        }
    }
    std::sort(out.begin(), out.end(), [](const SaveGame& a, const SaveGame& b) { return a.updated > b.updated; });
    return "";
}

std::string writeSave(const std::filesystem::path& dir, const SaveGame& game) {
    Json json = Json::makeObject();
    json["id"] = Json::str(game.id);
    json["name"] = Json::str(game.name.empty() ? tr("Partida", "Game") : game.name);
    json["playSeconds"] = Json::makeNumber(game.playSeconds);
    json["updated"] = Json::str(game.updated.empty() ? nowStamp() : game.updated);
    json["trainer"] = Json::str(game.trainer);
    json["fightIndex"] = Json::makeNumber(game.fightIndex);
    json["timer"] = Json::makeNumber(game.timer);
    json["rng"] = Json::str(std::to_string(game.rng));
    json["profile"] = profileToJson(game.profile);
    if (game.hasBattle) {
        Json battle = Json::makeObject();
        battle["round"] = Json::makeNumber(game.battle.round);
        battle["player"] = fighterJson(game.battle.player);
        battle["enemy"] = fighterJson(game.battle.enemy);
        json["battle"] = std::move(battle);
    }
    return writeAtomic(slotPath(dir, game.id), json);
}

std::string readSave(const std::filesystem::path& dir, const std::string& id, SaveGame& game, const Catalog& catalog) {
    const std::filesystem::path file = slotPath(dir, id);
    try {
        game = readGame(Json::loadFile(file.string()), catalog);
        return "";
    } catch (const std::exception&) {
    }
    try {
        game = readGame(Json::loadFile(file.string() + ".bak"), catalog);
        return "";
    } catch (const std::exception& ex) {
        return ex.what();
    }
}

std::string removeSave(const std::filesystem::path& dir, const std::string& id) {
    std::error_code error;
    std::filesystem::remove(slotPath(dir, id), error);
    std::filesystem::remove(slotPath(dir, id).string() + ".bak", error);
    return "";
}

std::string importLegacyProfile(const std::filesystem::path& profileFile, const std::filesystem::path& dir, const Catalog& catalog, std::string& createdId) {
    createdId.clear();
    std::vector<SaveGame> existing;
    const std::string listed = listSaves(dir, existing, catalog);
    if (!listed.empty()) return listed;
    if (!existing.empty()) return "";
    Profile legacy;
    const std::string loaded = loadProfile(legacy, profileFile.string(), catalog);
    if (!loaded.empty() || !legacy.hasChicken) return "";
    SaveGame game;
    game.id = "legacy";
    game.name = legacy.chicken.name.empty() ? tr("Partida", "Game") : legacy.chicken.name;
    game.profile = std::move(legacy);
    game.updated = nowStamp();
    game.trainer = game.profile.campaign.cleared > 0 ? std::string(tr("Avance ", "Progress ")) + std::to_string(game.profile.campaign.cleared) : std::string(tr("Sin empezar", "Not started"));
    const std::string saved = writeSave(dir, game);
    if (!saved.empty()) return saved;
    createdId = game.id;
    return "";
}

}  // namespace gallimon

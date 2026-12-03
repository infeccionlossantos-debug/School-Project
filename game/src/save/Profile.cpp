#include "save/Profile.hpp"

#include "data/Catalog.hpp"
#include "json/Json.hpp"
#include "sim/Formulas.hpp"
#include "text/Text.hpp"

#include <algorithm>
#include <filesystem>
#include <stdexcept>

namespace gallimon {
namespace {

Json chickenJson(const Chicken& chicken) {
    Json json = Json::makeObject();
    json["name"] = Json::str(chicken.name);
    json["species"] = Json::str(chicken.species);
    json["tipo"] = Json::str(chicken.tipo);
    json["level"] = Json::makeNumber(chicken.level);
    json["xp"] = Json::makeNumber(chicken.xp);
    json["hp"] = Json::makeNumber(chicken.hp);
    json["currentHp"] = Json::makeNumber(chicken.currentHp);
    json["atk"] = Json::makeNumber(chicken.atk);
    json["def"] = Json::makeNumber(chicken.def);
    json["spd"] = Json::makeNumber(chicken.spd);
    json["wins"] = Json::makeNumber(chicken.wins);
    json["losses"] = Json::makeNumber(chicken.losses);
    Json abilities = Json::makeArray();
    for (const std::string& id : chicken.abilities) abilities.push(Json::str(id));
    json["abilities"] = std::move(abilities);
    Json learned = Json::makeArray();
    for (const std::string& id : chicken.learned) learned.push(Json::str(id));
    json["learned"] = std::move(learned);
    return json;
}

Chicken chickenFrom(const Json& json) {
    Chicken chicken;
    chicken.name = json.textOr("name", tr("Sin nombre", "Unnamed"));
    chicken.species = json.textOr("species", "");
    chicken.tipo = json.textOr("tipo", "normal");
    chicken.level = static_cast<int>(json.numberOr("level", 1));
    chicken.xp = static_cast<int>(json.numberOr("xp", 0));
    chicken.hp = json.numberOr("hp", 1);
    chicken.currentHp = json.contains("currentHp") ? json.numberOr("currentHp", 0) : chicken.hp;
    chicken.atk = json.numberOr("atk", 0);
    chicken.def = json.numberOr("def", 0);
    chicken.spd = json.numberOr("spd", 0);
    chicken.wins = static_cast<int>(json.numberOr("wins", 0));
    chicken.losses = static_cast<int>(json.numberOr("losses", 0));
    if (const Json* abilities = json.find("abilities"); abilities && abilities->isArray()) {
        for (const Json& entry : abilities->array()) {
            if (entry.isString()) chicken.abilities.push_back(entry.string());
        }
    }
    if (const Json* learned = json.find("learned"); learned && learned->isArray()) {
        for (const Json& entry : learned->array()) {
            if (entry.isString()) chicken.learned.push_back(entry.string());
        }
    }
    return chicken;
}

}  // namespace

Json profileToJson(const Profile& profile) {
    Json json = Json::makeObject();
    json["hasChicken"] = Json::makeBool(profile.hasChicken);
    if (profile.hasChicken) json["chicken"] = chickenJson(profile.chicken);
    Json items = Json::makeObject();
    for (const auto& [id, qty] : profile.items) items[id] = Json::makeNumber(qty);
    json["items"] = std::move(items);
    Json campaign = Json::makeObject();
    campaign["active"] = Json::makeBool(profile.campaign.active);
    campaign["cleared"] = Json::makeNumber(profile.campaign.cleared);
    campaign["complete"] = Json::makeBool(profile.campaign.complete);
    json["campaign"] = std::move(campaign);
    return json;
}

std::string writeProfileFile(const Profile& profile, const std::string& path) {
    std::filesystem::path file(path);
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path());
    const std::string temp = path + ".tmp";
    profileToJson(profile).saveFile(temp);
    std::error_code copied;
    std::filesystem::copy_file(temp, file, std::filesystem::copy_options::overwrite_existing, copied);
    std::error_code removed;
    std::filesystem::remove(temp, removed);
    if (copied) return std::string(tr("No se pudo guardar ", "Could not save ")) + path;
    return "";
}

std::string profileFromJson(Profile& profile, const Json& json, const Catalog& catalog) {
    try {
        if (!json.isObject()) throw std::runtime_error(tr("el perfil no es un objeto", "the profile is not an object"));
        Profile loaded;
        if (const Json* chicken = json.find("chicken"); chicken && chicken->isObject()) {
            loaded.chicken = chickenFrom(*chicken);
            loaded.hasChicken = true;
            if (!loaded.chicken.species.empty()) {
                if (const Species* species = catalog.findSpecies(loaded.chicken.species)) {
                    loaded.chicken.tipo = species->tipo;
                }
            } else {
                loaded.chicken.tipo = typeInfo(catalog.settings(), loaded.chicken.tipo).id;
            }
        }
        if (const Json* items = json.find("items"); items && items->isObject()) {
            for (const auto& [id, qty] : items->object()) {
                if (qty.isNumber()) loaded.items[id] = static_cast<int>(qty.number());
            }
        }
        if (auto flag = json.optionalBool("hasChicken")) loaded.hasChicken = *flag && loaded.hasChicken;
        if (const Json* campaign = json.find("campaign"); campaign && campaign->isObject()) {
            loaded.campaign.active = campaign->optionalBool("active").value_or(false);
            loaded.campaign.cleared = std::max(0, static_cast<int>(campaign->numberOr("cleared", 0)));
            loaded.campaign.complete = campaign->optionalBool("complete").value_or(false);
        }
        if (loaded.hasChicken && (loaded.chicken.level < 1 || loaded.chicken.hp < 1)) {
            throw std::runtime_error(tr("la ficha del perfil no es válida", "the profile sheet is not valid"));
        }
        profile = std::move(loaded);
        return "";
    } catch (const std::exception& ex) {
        return ex.what();
    }
}

std::string saveProfile(const Profile& profile, const std::string& path) {
    try {
        std::error_code error;
        if (std::filesystem::is_regular_file(path, error)) {
            std::filesystem::copy_file(path, path + ".bak", std::filesystem::copy_options::overwrite_existing, error);
            if (error) return tr("No se pudo copiar el guardado anterior", "The previous save could not be copied");
        }
        return writeProfileFile(profile, path);
    } catch (const std::exception& ex) {
        return ex.what();
    }
}

std::string readProfile(Profile& profile, const std::string& path, const Catalog& catalog) {
    try {
        return profileFromJson(profile, Json::loadFile(path), catalog);
    } catch (const std::exception& ex) {
        return ex.what();
    }
}

std::string loadProfile(Profile& profile, const std::string& path, const Catalog& catalog) {
    const std::string error = readProfile(profile, path, catalog);
    if (error.empty()) return "";
    Profile recovered;
    const std::string backup = readProfile(recovered, path + ".bak", catalog);
    if (!backup.empty()) return error;
    profile = std::move(recovered);
    writeProfileFile(profile, path);
    return "";
}

}  // namespace gallimon

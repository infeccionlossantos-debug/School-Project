#include "data/Demo.hpp"

#include "data/Catalog.hpp"
#include "json/Json.hpp"
#include "sim/Formulas.hpp"
#include "text/Text.hpp"

namespace gallimon {
namespace {

std::string readAbilities(const Json& json, const Catalog& catalog, const std::string& who, std::vector<std::string>& out) {
    const Json* list = json.find("abilities");
    if (!list || !list->isArray() || list->array().size() != 3) {
        return who + std::string(tr(" necesita tres habilidades.", " needs three abilities."));
    }
    out.clear();
    for (const Json& entry : list->array()) {
        if (!entry.isString()) return who + std::string(tr(" tiene una habilidad ilegible.", " has an unreadable ability."));
        const std::string& id = entry.string();
        if (!catalog.findAbility(id)) return who + std::string(tr(" usa una habilidad que no existe: ", " uses an ability that does not exist: ")) + id;
        out.push_back(id);
    }
    return "";
}

std::string readChicken(const Json& json, const Catalog& catalog, const std::string& who, Chicken& chicken) {
    if (!json.isObject()) return who + std::string(tr(" no tiene ficha.", " has no sheet."));
    if (!json.contains("name") || !json.contains("tipo") || !json.contains("level") || !json.contains("hp") ||
        !json.contains("atk") || !json.contains("def") || !json.contains("spd")) {
        return who + std::string(tr(" no trae nombre, tipo, nivel o estadísticas.", " is missing a name, type, level, or stats."));
    }
    chicken = Chicken{};
    chicken.name = json.textOr("name", "");
    chicken.species = json.textOr("species", "");
    chicken.tipo = typeInfo(catalog.settings(), json.textOr("tipo", "normal")).id;
    chicken.level = static_cast<int>(json.numberOr("level", 1));
    chicken.xp = static_cast<int>(json.numberOr("xp", 0));
    chicken.hp = json.numberOr("hp", 1);
    chicken.currentHp = chicken.hp;
    chicken.atk = json.numberOr("atk", 0);
    chicken.def = json.numberOr("def", 0);
    chicken.spd = json.numberOr("spd", 0);
    const std::string abilities = readAbilities(json, catalog, who, chicken.abilities);
    if (!abilities.empty()) return abilities;
    chicken.learned = chicken.abilities;
    return "";
}

}  // namespace

std::string loadDemo(DemoRoster& roster, const std::string& path, const Catalog& catalog) {
    try {
        const Json json = Json::loadFile(path);
        DemoRoster loaded;
        const Json* player = json.find("player");
        if (!player) return tr("La demo no tiene jugador.", "The demo has no player.");
        const std::string playerError = readChicken(*player, catalog, "El jugador", loaded.player);
        if (!playerError.empty()) return playerError;
        if (const Json* items = json.find("items"); items && items->isObject()) {
            for (const auto& [id, qty] : items->object()) {
                if (qty.isNumber()) loaded.items[id] = static_cast<int>(qty.number());
            }
        }
        const Json* trainers = json.find("trainers");
        if (!trainers || !trainers->isArray() || trainers->array().empty()) return tr("La demo no tiene entrenadores.", "The demo has no trainers.");
        int order = 0;
        for (const Json& entry : trainers->array()) {
            ++order;
            if (!entry.isObject() || !entry.contains("id") || !entry.contains("name") || !entry.contains("chicken")) {
                return tr("Un entrenador de la demo está incompleto.", "A demo trainer is incomplete.");
            }
            Trainer trainer;
            trainer.id = entry.textOr("id", "");
            trainer.name = entry.textOr("name", "");
            trainer.enabled = true;
            trainer.order = order;
            trainer.xpReward = static_cast<int>(entry.numberOr("xpReward", 0));
            const std::string chickenError = readChicken(entry.at("chicken"), catalog, trainer.name, trainer.chicken);
            if (!chickenError.empty()) return chickenError;
            if (const Json* lines = entry.find("dialogue"); lines && lines->isArray()) {
                for (const Json& line : lines->array()) {
                    if (!line.isString() || line.string().empty()) continue;
                    DialogueNode node;
                    node.npcText = line.string();
                    trainer.dialogue.push_back(std::move(node));
                }
            }
            if (trainer.dialogue.empty()) return trainer.name + std::string(tr(" no tiene diálogo.", " has no dialogue."));
            loaded.trainers.push_back(std::move(trainer));
        }
        roster = std::move(loaded);
        return "";
    } catch (const std::exception& ex) {
        return ex.what();
    }
}

void prepareDemoBattle(Chicken& chicken) {
    if (chicken.hp < 1) chicken.hp = 1;
    chicken.currentHp = chicken.hp;
}

TrainerGate trainerGate(const CampaignProgress& progress, int index, int count) {
    if (index < 0 || index >= count) return TrainerGate::Locked;
    if (index < progress.cleared) return TrainerGate::Beaten;
    if (!progress.complete && index == progress.cleared) return TrainerGate::Open;
    return TrainerGate::Locked;
}

}  // namespace gallimon

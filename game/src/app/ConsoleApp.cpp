#include "app/ConsoleApp.hpp"

#include "app/Paths.hpp"
#include "app/UserSettings.hpp"
#include "data/Catalog.hpp"
#include "gfx/Presentation.hpp"
#include "rng/Rng.hpp"
#include "save/Profile.hpp"
#include "sim/Battle.hpp"
#include "sim/Formulas.hpp"
#include "text/Text.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>

namespace gallimon {
namespace {

std::string line() {
    std::string text;
    if (!std::getline(std::cin, text)) return "quit";
    std::size_t begin = 0;
    while (begin < text.size() && (text[begin] == ' ' || text[begin] == '\t')) ++begin;
    std::size_t end = text.size();
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r')) --end;
    return text.substr(begin, end - begin);
}

int asInt(const std::string& text, int fallback) {
    if (text.empty()) return fallback;
    try {
        std::size_t used = 0;
        const int value = std::stoi(text, &used);
        if (used != text.size()) return fallback;
        return value;
    } catch (const std::exception&) {
        return fallback;
    }
}

void printChicken(const Catalog& catalog, const Chicken& chicken) {
    const int needed = xpNeeded(catalog.settings(), chicken.level);
    std::cout << chicken.name << "  nv" << chicken.level << "  " << catalog.typeLabel(chicken.tipo);
    if (!chicken.species.empty()) {
        if (const Species* species = catalog.findSpecies(chicken.species)) {
            std::cout << "  " << shown("species", species->id, "label", species->label) << " (" << catalog.rarityLabel(species->rarity) << ")";
        }
    }
    std::cout << "\nHP " << static_cast<int>(chicken.currentHp) << "/" << static_cast<int>(chicken.hp)
              << "  ATK " << static_cast<int>(chicken.atk)
              << "  DEF " << static_cast<int>(chicken.def)
              << "  SPD " << static_cast<int>(chicken.spd)
              << "\nXP " << chicken.xp << "/" << needed
              << tr("  victorias ", "  wins ") << chicken.wins
              << tr("  derrotas ", "  losses ") << chicken.losses << "\n" << tr("Habilidades:", "Abilities:");
    for (const std::string& id : chicken.abilities) {
        const Ability* ability = catalog.findAbility(id);
        std::cout << " " << (ability ? shown("abilities", ability->id, "label", ability->label) : id);
    }
    std::cout << "\n";
}

void printItems(const Catalog& catalog, const Profile& profile) {
    std::cout << tr("Objetos:\n", "Items:\n");
    bool any = false;
    for (const BattleItem& item : catalog.settings().battleItems) {
        const auto it = profile.items.find(item.item);
        const int qty = it == profile.items.end() ? 0 : it->second;
        std::cout << "  " << shown("items", item.item, "label", item.label) << " x" << qty << "  (" << shown("items", item.item, "desc", item.desc) << ")\n";
        any = true;
    }
    if (!any) std::cout << tr("  (ninguno de combate)\n", "  (no battle items)\n");
}

int dialogue(const Trainer& trainer) {
    if (trainer.dialogue.empty()) return 1;
    int node = 0;
    while (node >= 0 && node < static_cast<int>(trainer.dialogue.size())) {
        const DialogueNode& row = trainer.dialogue[static_cast<std::size_t>(node)];
        std::cout << "\n" << trainer.name << ": " << shownLine(trainer.id, node, row.npcText) << "\n";
        for (std::size_t i = 0; i < row.options.size(); ++i) {
            std::cout << (i + 1) << ") " << row.options[i].text << "\n";
        }
        std::cout << "> ";
        const int pick = asInt(line(), 0) - 1;
        if (pick < 0 || pick >= static_cast<int>(row.options.size())) return 0;
        const DialogueOption& option = row.options[static_cast<std::size_t>(pick)];
        if (option.action == "fight") return 1;
        if (option.action == "next" && option.nextDialogue >= 1) {
            node = option.nextDialogue - 1;
            continue;
        }
        return 0;
    }
    return 0;
}

void battleStats(const Battle& battle) {
    for (int side = 0; side < 2; ++side) {
        const Fighter& fighter = battle.fighter(side);
        std::cout << (side == 0 ? tr("Tu ", "You ") : tr("Rival ", "Foe ")) << fighter.name
                  << "  HP " << static_cast<int>(fighter.hp) << "/" << static_cast<int>(fighter.maxHp)
                  << "  ATK " << static_cast<int>(fighter.atk)
                  << "  DEF " << static_cast<int>(fighter.def)
                  << "  SPD " << static_cast<int>(fighter.spd)
                  << tr("  cambios ATK ", "  ATK changes ") << fighter.statChanges.at("atk")
                  << " DEF " << fighter.statChanges.at("def")
                  << " SPD " << fighter.statChanges.at("spd") << "\n";
    }
}

void battleLog(const Battle& battle) {
    for (const BattleLog& entry : battle.log()) {
        std::cout << entry.text << "\n";
    }
}

void fight(Catalog& catalog, Profile& profile, Rng& rng, const Trainer& trainer) {
    Chicken enemy = trainer.chicken;
    enemy.currentHp = enemy.hp;
    Battle battle(catalog, rng, profile.chicken, enemy, &trainer);
    std::cout << "\n" << tr("Combate contra ", "Battle against ") << trainer.name << ". " << tr("Turno de ", "Turn of ") << catalog.settings().duel.turnTime
              << tr(" s en el original; aquí eliges cuando quieras.\n", " s in the original; here you choose whenever you want.\n");
    while (battle.active()) {
        const Fighter& mine = battle.fighter(0);
        const Fighter& theirs = battle.fighter(1);
        std::cout << "\n" << tr("Turno ", "Turn ") << battle.round()
                  << "  " << mine.name << " " << static_cast<int>(mine.hp) << "/" << static_cast<int>(mine.maxHp)
                  << "  vs  " << theirs.name << " " << static_cast<int>(theirs.hp) << "/" << static_cast<int>(theirs.maxHp)
                  << "\n";
        for (std::size_t i = 0; i < mine.abilities.size(); ++i) {
            const Ability* ability = catalog.findAbility(mine.abilities[i]);
            const int pp = mine.pp.count(mine.abilities[i]) ? mine.pp.at(mine.abilities[i]) : 0;
            std::cout << (i + 1) << ") " << (ability ? shown("abilities", ability->id, "label", ability->label) : mine.abilities[i]) << "  PP " << pp << "\n";
        }
        std::cout << tr("o) objeto   e) estadísticas   h) historial   t) dejar pasar el tiempo   r) rendirse\n> ",
                        "o) item   e) stats   h) log   t) let time pass   r) forfeit\n> ");
        const std::string choice = line();
        if (choice == "r") {
            battle.surrender(0);
            break;
        }
        if (choice == "e") {
            battleStats(battle);
            continue;
        }
        if (choice == "h") {
            battleLog(battle);
            continue;
        }
        if (choice == "t") {
            battle.selectTimeout(0);
        } else if (choice == "o") {
            const auto& items = catalog.settings().battleItems;
            for (std::size_t i = 0; i < items.size(); ++i) {
                const int qty = profile.items.count(items[i].item) ? profile.items[items[i].item] : 0;
                std::cout << (i + 1) << ") " << shown("items", items[i].item, "label", items[i].label) << " x" << qty << "\n";
            }
            std::cout << "> ";
            const int index = asInt(line(), 0) - 1;
            if (index < 0 || index >= static_cast<int>(items.size())) continue;
            if (!battle.selectItem(0, items[static_cast<std::size_t>(index)].item, profile.items)) {
                std::cout << tr("No puedes usar ese objeto.\n", "You cannot use that item.\n");
                continue;
            }
        } else {
            const int index = asInt(choice, 0) - 1;
            if (index < 0 || index >= static_cast<int>(mine.abilities.size())) continue;
            if (!battle.selectAbility(0, mine.abilities[static_cast<std::size_t>(index)])) {
                std::cout << tr("No te quedan usos de esa habilidad.\n", "You have no uses left of that ability.\n");
                continue;
            }
        }
        if (battle.active() && battle.fighter(1).action.empty()) battle.chooseNpc(1);
        if (!battle.log().empty()) std::cout << battle.log().back().text << "\n";
    }
    battle.applyOutcome(profile.chicken, profile.items);
    std::cout << "\n" << battle.resultText() << "\n";
    printChicken(catalog, profile.chicken);
    if (!battle.drops().empty()) {
        std::cout << tr("Botín guardado en el perfil. Usa guardar para escribirlo en disco.\n", "Loot was stored in the profile. Use save to write it to disk.\n");
    }
}

void newChicken(Catalog& catalog, Profile& profile, Rng& rng) {
    std::cout << tr("\nEspecies:\n0) al azar, con el peso del catálogo\n", "\nSpecies:\n0) random, using the catalog weights\n");
    for (std::size_t i = 0; i < catalog.speciesOrder().size(); ++i) {
        const Species* species = catalog.findSpecies(catalog.speciesOrder()[i]);
        if (!species) continue;
        std::cout << (i + 1) << ") " << shown("species", species->id, "label", species->label) << "  " << catalog.typeLabel(species->tipo)
                  << tr("  peso ", "  weight ") << species->weight << "\n";
    }
    std::cout << "> ";
    const int pick = asInt(line(), 0);
    Chicken chicken;
    if (pick <= 0) chicken = catalog.generateRandom(rng);
    else if (pick <= static_cast<int>(catalog.speciesOrder().size())) {
        chicken = catalog.generate(catalog.speciesOrder()[static_cast<std::size_t>(pick - 1)], rng);
    }
    if (chicken.species.empty()) {
        std::cout << tr("No se pudo crear el gallo.\n", "The rooster could not be created.\n");
        return;
    }
    std::cout << tr("Nombre (máximo ", "Name (maximum ") << catalog.settings().maxNameLength << "): ";
    std::string name = line();
    if (static_cast<int>(name.size()) > catalog.settings().maxNameLength) {
        name.resize(static_cast<std::size_t>(catalog.settings().maxNameLength));
    }
    if (!name.empty()) chicken.name = name;
    profile.chicken = chicken;
    profile.hasChicken = true;
    printChicken(catalog, profile.chicken);
}

}  // namespace

int runConsole(int argc, char** argv) {
    std::uint64_t seed = 1;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--seed" && i + 1 < argc) {
            seed = static_cast<std::uint64_t>(std::stoull(argv[++i]));
        }
    }
    Catalog catalog;
    const std::string catalogs = dataRoot().string();
    const std::string savePath = profilePath().string();
    const std::string error = catalog.load(catalogs);
    if (!error.empty()) {
        std::cout << tr("No se pudieron cargar los catálogos: ", "The catalogs could not be loaded: ") << error << "\n";
        return 1;
    }
    loadLocale(dataRoot() / "locale" / "en.json");
    Presentation prefs;
    prefs.load((assetsRoot() / "presentation.json").string(), nullptr);
    const UserSettings user = loadUserSettings(userSettingsPath(), prefs.musicVolume(), prefs.effectVolume());
    setLanguage(user.language == "en" ? Language::English : Language::Spanish);
    PcgRng rng(seed);
    Profile profile;
    std::cout << "Gallimon. " << tr("Semilla ", "Seed ") << seed << ". " << tr("Catálogos: ", "Catalogs: ") << catalog.abilityCount()
              << tr(" habilidades, ", " abilities, ") << catalog.speciesCount() << tr(" especies, ", " species, ") << catalog.trainers().size()
              << tr(" entrenadores.\n", " trainers.\n");
    while (true) {
        std::cout << tr("\n1) nuevo gallo  2) cargar  3) guardar  4) ficha  5) subir nivel\n",
                        "\n1) new rooster  2) load  3) save  4) sheet  5) level up\n")
                  << tr("6) curar fuera de combate  7) combatir  8) salir\n> ",
                        "6) heal outside battle  7) battle  8) quit\n> ");
        const std::string choice = line();
        if (choice == "8" || choice == "salir" || choice == "quit") return 0;
        if (choice == "1") newChicken(catalog, profile, rng);
        else if (choice == "2") {
            const std::string failed = loadProfile(profile, savePath, catalog);
            std::cout << (failed.empty() ? tr("Perfil cargado.\n", "Profile loaded.\n") : failed + "\n");
            if (failed.empty() && profile.hasChicken) printChicken(catalog, profile.chicken);
        } else if (choice == "3") {
            const std::string failed = saveProfile(profile, savePath);
            std::cout << (failed.empty() ? std::string(tr("Guardado en ", "Saved to ")) + savePath + ".\n" : failed + "\n");
        } else if (choice == "4") {
            if (!profile.hasChicken) std::cout << tr("Todavía no tienes gallo.\n", "You do not have a rooster yet.\n");
            else {
                printChicken(catalog, profile.chicken);
                printItems(catalog, profile);
            }
        } else if (choice == "5") {
            if (!profile.hasChicken) continue;
            const int needed = xpNeeded(catalog.settings(), profile.chicken.level);
            std::cout << "XP " << profile.chicken.xp << "/" << needed << tr(". Estadística (hp, atk, def, spd): ", ". Stat (hp, atk, def, spd): ");
            if (!tryLevelUp(profile.chicken, catalog.settings(), line())) std::cout << tr("No se puede subir ahora.\n", "It cannot level up right now.\n");
            else printChicken(catalog, profile.chicken);
        } else if (choice == "6") {
            if (!profile.hasChicken) continue;
            const std::string& item = catalog.settings().healItem;
            const auto it = profile.items.find(item);
            if (it == profile.items.end() || it->second < 1) {
                std::cout << tr("No tienes ", "You do not have ") << item << ".\n";
                continue;
            }
            it->second -= 1;
            profile.chicken.currentHp = std::min(profile.chicken.hp, profile.chicken.currentHp + catalog.settings().healAmount);
            std::cout << tr("Curado ", "Healed ") << catalog.settings().healAmount << ". HP "
                      << static_cast<int>(profile.chicken.currentHp) << "/" << static_cast<int>(profile.chicken.hp) << "\n";
        } else if (choice == "7") {
            if (!profile.hasChicken) {
                std::cout << tr("Primero crea o carga un gallo.\n", "Create or load a rooster first.\n");
                continue;
            }
            const auto& trainers = catalog.trainers();
            for (std::size_t i = 0; i < trainers.size(); ++i) {
                if (!trainers[i].enabled) continue;
                std::cout << (i + 1) << ") " << trainers[i].name << "  nv" << trainers[i].chicken.level
                          << "  XP " << trainers[i].xpReward << "\n";
            }
            std::cout << "> ";
            const int index = asInt(line(), 0) - 1;
            if (index < 0 || index >= static_cast<int>(trainers.size()) || !trainers[static_cast<std::size_t>(index)].enabled) continue;
            const Trainer& trainer = trainers[static_cast<std::size_t>(index)];
            if (dialogue(trainer) == 1) fight(catalog, profile, rng, trainer);
        }
    }
}

}  // namespace gallimon

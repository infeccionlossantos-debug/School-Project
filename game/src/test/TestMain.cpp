#include "app/BattleScreen.hpp"
#include "app/Paths.hpp"
#include "app/UserSettings.hpp"
#include "audio/Audio.hpp"
#include "data/Catalog.hpp"
#include "gfx/Presentation.hpp"
#include "data/Demo.hpp"
#include "gfx/Renderer.hpp"
#include "json/Json.hpp"
#include "rng/Rng.hpp"
#include "save/Profile.hpp"
#include "save/Slots.hpp"
#include "sim/Battle.hpp"
#include "sim/Formulas.hpp"
#include "text/Text.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <tuple>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

int failures = 0;

void expect(bool ok, const std::string& name) {
    if (ok) return;
    ++failures;
    std::cout << "FALLO  " << name << "\n";
}

gallimon::Chicken bird(const std::string& name, const std::string& tipo, double hp, double atk, double def, double spd,
                       std::vector<std::string> abilities) {
    gallimon::Chicken chicken;
    chicken.name = name;
    chicken.tipo = tipo;
    chicken.hp = hp;
    chicken.currentHp = hp;
    chicken.atk = atk;
    chicken.def = def;
    chicken.spd = spd;
    chicken.level = 1;
    chicken.abilities = std::move(abilities);
    return chicken;
}

bool reachClip(gallimon::BattleScreen& screen, int side, const std::string& name) {
    int guard = 0;
    while (screen.clipName(side) != name && guard < 500) {
        screen.update(0.05);
        ++guard;
    }
    return screen.clipName(side) == name;
}

bool finishClip(gallimon::BattleScreen& screen, int side, const std::string& name) {
    int guard = 0;
    while (screen.clipName(side) == name && guard < 500) {
        screen.update(0.05);
        ++guard;
    }
    return screen.clipName(side) != name;
}

void both(gallimon::Battle& battle, const std::string& player, const std::string& enemy) {
    battle.selectAbility(0, player);
    battle.selectAbility(1, enemy);
}

gallimon::Ability estado(const std::string& id, const std::string& status, int value, int turns) {
    gallimon::Ability ability;
    ability.id = id;
    ability.label = id;
    ability.icon = "*";
    ability.kind = gallimon::AbilityKind::Estado;
    ability.tipo = "normal";
    ability.hasStatus = true;
    ability.status = status;
    ability.statusChance = 100;
    ability.statusTurns = turns;
    ability.statusValue = value;
    return ability;
}

}  // namespace

int main() {
    using namespace gallimon;
    {
        const Json present = Json::parse("{\"a\":0}");
        const Json absent = Json::parse("{}");
        expect(present.optionalNumber("a").has_value() && *present.optionalNumber("a") == 0, "el cero explícito se conserva");
        expect(!absent.optionalNumber("a").has_value(), "el campo ausente no es cero");
        const Json back = Json::parse(present.dump());
        expect(back.optionalNumber("a").has_value() && *back.optionalNumber("a") == 0, "el cero sobrevive al volcado");
    }

    Catalog catalog;
    const std::string error = catalog.load("data");
    expect(error.empty(), "carga de catálogos: " + error);
    expect(catalog.abilityCount() == 51, "51 habilidades");
    expect(catalog.speciesCount() == 16, "16 especies");
    expect(catalog.trainers().size() == 11, "11 entrenadores");
    expect(catalog.findAbility("test") == nullptr, "test borrada");
    expect(catalog.findAbility("test2") == nullptr, "test2 borrada");
    expect(catalog.findAbility("test3") == nullptr, "test3 borrada");
    expect(catalog.findAbility("test_paralisis") == nullptr, "test_paralisis no está indexada");
    expect(catalog.settings().pp.at("debuff") == 10, "PP de debuff sale de settings.json");
    expect(catalog.settings().pp.at("buff") == 10, "PP de buff sale de settings.json");
    expect(catalog.settings().healAmount == 25, "curación fuera de combate 25");
    expect(std::abs(catalog.settings().critChance - 0.10) < 1e-9, "crítico 0.10");
    expect(std::abs(catalog.settings().critMultiplier - 2.0) < 1e-9, "multiplicador 2");
    expect(catalog.settings().duel.lungeHold == 300, "lungeHold de settings.json");
    const Ability* brillo = catalog.findAbility("brillo_cegador");
    const Ability* maldicion = catalog.findAbility("maldicion_celestial_atk");
    const Ability* picotazo = catalog.findAbility("picotazo");
    expect(brillo && brillo->damagePercent.has_value() && *brillo->damagePercent == 0, "brillo_cegador escribe 0");
    expect(maldicion && !maldicion->damagePercent.has_value(), "la maldición no trae damagePercent");
    expect(picotazo && !picotazo->bonusDamage.has_value(), "picotazo no trae bonusDamage");
    expect(catalog.findTrainer("tommy_rivas") != nullptr, "Tommy existe");
    expect(catalog.findTrainer("bunker_bermudez") && catalog.findTrainer("bunker_bermudez")->chicken.level == 25, "Búnker nv25");

    QueueRng quiet;
    {
        Battle battle(catalog, quiet, bird("A", "normal", 80, 20, 10, 20, {"picotazo"}), bird("B", "normal", 80, 1, 10, 1, {"grito"}), nullptr);
        both(battle, "picotazo", "grito");
        expect(battle.fighter(1).hp == 70, "daño normal 10");
    }
    {
        quiet.pushInt(3);
        quiet.pushUnit(0.0);
        Battle battle(catalog, quiet, bird("A", "agua", 80, 20, 10, 20, {"vomitar"}), bird("B", "fuego", 200, 1, 10, 1, {"grito"}), nullptr);
        both(battle, "vomitar", "grito");
        expect(battle.fighter(1).hp == 154, "varianza 3, tipo x2 y crítico = 46");
    }
    {
        Battle battle(catalog, quiet, bird("A", "agua", 80, 20, 10, 20, {"vomitar"}), bird("B", "fuego", 80, 1, 10, 1, {"grito"}), nullptr);
        both(battle, "vomitar", "grito");
        expect(battle.fighter(1).hp == 60, "ventaja de tipo x2");
    }
    {
        Battle battle(catalog, quiet, bird("A", "normal", 80, 20, 10, 20, {"picotazo_doble"}), bird("B", "normal", 80, 1, 10, 1, {"grito"}), nullptr);
        both(battle, "picotazo_doble", "grito");
        expect(battle.fighter(1).hp == 68, "doble 6+6");
    }
    {
        Chicken healer = bird("A", "fuego", 40, 20, 0, 20, {"pico_sanguinario"});
        healer.currentHp = 20;
        Battle battle(catalog, quiet, healer, bird("B", "normal", 80, 1, 10, 1, {"grito"}), nullptr);
        both(battle, "pico_sanguinario", "grito");
        expect(battle.fighter(1).hp == 72, "drenaje hace 8");
        expect(battle.fighter(0).hp == 28, "drenaje cura 8");
    }
    {
        quiet.pushUnit(0.0);
        Battle battle(catalog, quiet, bird("A", "normal", 80, 20, 10, 20, {"picotazo"}), bird("B", "normal", 80, 1, 10, 1, {"grito"}), nullptr);
        both(battle, "picotazo", "grito");
        expect(battle.fighter(1).hp == 60, "crítico duplica después del suelo");
    }
    {
        Battle battle(catalog, quiet, bird("A", "sombra", 80, 10, 0, 20, {"grito_desquiciado"}), bird("B", "normal", 80, 1, 0, 1, {"grito"}), nullptr);
        both(battle, "grito_desquiciado", "grito");
        expect(battle.fighter(1).hp == 75, "el buff de ATK entra antes del daño");
        expect(battle.fighter(0).atk == 14, "ATK temporal +4");
    }
    {
        Battle battle(catalog, quiet, bird("A", "fuego", 80, 10, 0, 20, {"contagiar"}), bird("B", "normal", 80, 1, 20, 1, {"grito"}), nullptr);
        both(battle, "contagiar", "grito");
        expect(battle.fighter(1).hp == 76, "el debuff de DEF entra antes del daño");
        expect(battle.fighter(1).def == 15, "DEF temporal 15");
        expect(battle.fighter(1).statChanges.at("def") == -5, "el marcador resta el valor entero");
    }
    {
        Battle battle(catalog, quiet, bird("A", "fuego", 80, 10, 0, 20, {"contagiar"}), bird("B", "normal", 80, 1, 3, 1, {"grito"}), nullptr);
        both(battle, "contagiar", "grito");
        expect(battle.fighter(1).def == 1, "DEF no baja de 1");
        expect(battle.fighter(1).statChanges.at("def") == -5, "el marcador ignora el suelo");
    }
    {
        Battle battle(catalog, quiet, bird("A", "luz", 80, 20, 0, 20, {"brillo_cegador"}), bird("B", "normal", 80, 1, 0, 12, {"grito"}), nullptr);
        both(battle, "brillo_cegador", "grito");
        expect(battle.fighter(1).hp == 79, "brillo_cegador hace 1 con porcentaje 0");
        expect(battle.fighter(1).spd == 7, "brillo baja SPD");
    }
    {
        quiet.pushUnit(0.0);
        Battle battle(catalog, quiet, bird("A", "luz", 80, 20, 0, 20, {"brillo_cegador"}), bird("B", "normal", 80, 1, 0, 1, {"grito"}), nullptr);
        both(battle, "brillo_cegador", "grito");
        expect(battle.fighter(1).hp == 78, "el crítico de brillo convierte el 1 en 2");
    }
    {
        Battle battle(catalog, quiet, bird("A", "luz", 80, 20, 0, 20, {"maldicion_celestial_atk"}), bird("B", "normal", 80, 20, 10, 1, {"picotazo"}), nullptr);
        both(battle, "maldicion_celestial_atk", "picotazo");
        expect(battle.fighter(1).hp == 75, "la maldición ausente pega al 50%");
        expect(battle.fighter(1).atk == 10, "la maldición baja ATK");
    }

    catalog.addAbility(estado("prueba_paralisis", "paralizado", 100, 2));
    catalog.addAbility(estado("prueba_veneno", "envenenado", 8, 2));
    catalog.addAbility(estado("prueba_miedo", "miedo", 5, 1));
    catalog.addAbility(estado("prueba_confusion", "confusion", 100, 2));
    {
        Battle battle(catalog, quiet, bird("A", "normal", 80, 10, 0, 30, {"prueba_paralisis"}), bird("B", "normal", 80, 20, 0, 1, {"picotazo"}), nullptr);
        const int before = battle.fighter(1).pp.at("picotazo");
        both(battle, "prueba_paralisis", "picotazo");
        expect(battle.fighter(0).hp == 80, "la parálisis anula el ataque");
        expect(battle.fighter(1).pp.at("picotazo") == before - 1, "la parálisis gasta PP");
    }
    {
        Battle battle(catalog, quiet, bird("A", "normal", 80, 1, 0, 30, {"prueba_veneno"}), bird("B", "normal", 100, 0, 0, 1, {"picotazo"}), nullptr);
        both(battle, "prueba_veneno", "picotazo");
        expect(battle.fighter(1).hp == 92, "el veneno pega antes de actuar");
        expect(battle.fighter(0).hp == 79, "el atacante envenenado aún golpea, con mínimo 1");
    }
    {
        Battle battle(catalog, quiet, bird("A", "normal", 100, 1, 0, 30, {"prueba_miedo"}), bird("B", "normal", 100, 10, 0, 1, {"picotazo"}), nullptr);
        both(battle, "prueba_miedo", "picotazo");
        expect(battle.fighter(0).hp == 95, "el miedo baja el ATK antes del golpe");
        expect(battle.fighter(1).atk == 10, "un miedo de un turno se levanta al terminar la acción");
    }
    {
        Battle battle(catalog, quiet, bird("A", "normal", 100, 1, 0, 30, {"prueba_confusion"}), bird("B", "normal", 100, 20, 0, 1, {"picotazo"}), nullptr);
        both(battle, "prueba_confusion", "picotazo");
        expect(battle.fighter(0).hp == 100, "la confusión no golpea al rival");
        expect(battle.fighter(1).hp == 80, "la confusión redirige el golpe");
    }

    std::string speedItem;
    for (const BattleItem& item : catalog.settings().battleItems) {
        if (item.stat == "spd") speedItem = item.item;
    }
    expect(!speedItem.empty(), "hay poción de velocidad");
    {
        Battle battle(catalog, quiet, bird("A", "normal", 200, 1, 50, 5, {"picotazo"}), bird("B", "normal", 200, 1, 50, 10, {"picotazo"}), nullptr);
        both(battle, "picotazo", "picotazo");
        expect(battle.firstActor() == 1, "sin objeto gana el más rápido");
    }
    {
        std::map<std::string, int> bag{{speedItem, 1}};
        Battle battle(catalog, quiet, bird("A", "normal", 200, 1, 50, 5, {"picotazo"}), bird("B", "normal", 200, 1, 50, 10, {"picotazo"}), nullptr);
        battle.selectItem(0, speedItem, bag);
        battle.selectAbility(1, "picotazo");
        expect(bag[speedItem] == 0, "la poción se consume al elegirla");
        expect(battle.fighter(0).spd == 10, "la velocidad sube antes de ordenar");
        expect(battle.firstActor() == 0, "el empate de velocidad sale 1 y actúa el jugador");
    }
    {
        Battle battle(catalog, quiet, bird("A", "normal", 200, 5, 0, 20, {"picotazo_doble"}), bird("B", "normal", 200, 1, 0, 1, {"grito"}), nullptr);
        for (int i = 0; i < 5; ++i) both(battle, "picotazo_doble", "grito");
        expect(battle.fighter(0).pp.at("picotazo_doble") == 0, "el doble agota sus 5 PP");
        expect(!battle.selectAbility(0, "picotazo_doble"), "un clic con 0 PP se rechaza");
        const double hpBeforeTimeout = battle.fighter(1).hp;
        battle.selectTimeout(0);
        battle.selectAbility(1, "grito");
        expect(battle.fighter(0).pp.at("picotazo_doble") == 0, "el tiempo agota en cero y no baja de ahí");
        expect(battle.fighter(1).hp < hpBeforeTimeout, "el tiempo igual ejecuta la habilidad");
    }

    Chicken hero = bird("Héroe", "normal", 40, 12, 8, 6, {"picotazo", "grito"});
    const double atkBefore = hero.atk;
    {
        const Trainer* tommy = catalog.findTrainer("tommy_rivas");
        Chicken dummy = bird("Saco", "normal", 1, 1, 0, 1, {"grito"});
        Battle battle(catalog, quiet, hero, dummy, tommy);
        both(battle, "picotazo", "grito");
        expect(!battle.active() && battle.winner() == 0, "victoria");
        std::map<std::string, int> bag;
        battle.applyOutcome(hero, bag);
        expect(hero.wins == 1, "la victoria suma una");
        expect(hero.xp == tommy->xpReward, "la XP es la del entrenador");
        expect(hero.atk == atkBefore, "el ATK permanente no cambia");
        expect(hero.currentHp >= 1, "la vida guardada es al menos 1");
    }
    {
        Chicken weak = bird("Débil", "normal", 1, 10, 0, 1, {"picotazo"});
        weak.xp = 4;
        Chicken bully = bird("Fuerte", "normal", 80, 30, 0, 20, {"picotazo"});
        Battle battle(catalog, quiet, weak, bully, nullptr);
        both(battle, "picotazo", "picotazo");
        expect(battle.winner() == 1, "derrota");
        std::map<std::string, int> bag;
        battle.applyOutcome(weak, bag);
        expect(weak.losses == 1, "la derrota suma una");
        expect(weak.xp == 4, "la derrota no da XP");
        expect(weak.currentHp == 1, "la vida no se guarda en cero");
        expect(weak.atk == 10, "la derrota tampoco escribe el ATK temporal");
    }
    {
        Chicken quitter = bird("Rendición", "normal", 30, 10, 5, 5, {"picotazo"});
        Battle battle(catalog, quiet, quitter, bird("Otro", "normal", 30, 10, 5, 5, {"picotazo"}), nullptr);
        battle.surrender(0);
        std::map<std::string, int> bag;
        battle.applyOutcome(quitter, bag);
        expect(quitter.losses == 1 && quitter.xp == 0 && quitter.currentHp == 30, "la rendición cuenta como derrota");
    }
    {
        Chicken growing = bird("Novato", "normal", 40, 10, 4, 4, {"picotazo"});
        growing.xp = 15;
        expect(tryLevelUp(growing, catalog.settings(), "hp"), "sube de nivel");
        expect(growing.level == 2 && growing.hp == 45 && growing.currentHp == 45 && growing.atk == 10 && growing.xp == 0, "solo sube la estadística elegida");
        expect(!tryLevelUp(growing, catalog.settings(), "atk"), "sin XP no hay otro nivel");
    }
    {
        Profile profile;
        profile.hasChicken = true;
        profile.chicken = hero;
        profile.items["gallimon_inyeccion_vida"] = 2;
        const std::string saved = saveProfile(profile, "save/test-profile.json");
        expect(saved.empty(), "guarda el perfil");
        Profile loaded;
        const std::string loadedError = loadProfile(loaded, "save/test-profile.json", catalog);
        expect(loadedError.empty() && loaded.hasChicken, "carga el perfil");
        expect(loaded.chicken.name == hero.name && loaded.chicken.xp == hero.xp && loaded.chicken.atk == hero.atk, "el perfil conserva la ficha");
        expect(loaded.items["gallimon_inyeccion_vida"] == 2, "el perfil conserva objetos");
        expect(saveProfile(profile, "save/test-profile.json").empty(), "la segunda guarda deja una copia");
        {
            std::ofstream broken("save/test-profile.json", std::ios::binary);
            broken << "{ roto";
        }
        Profile recovered;
        expect(loadProfile(recovered, "save/test-profile.json", catalog).empty(), "un perfil roto vuelve a la copia");
        expect(recovered.hasChicken && recovered.chicken.name == hero.name, "la copia conserva el nombre");
        {
            std::ofstream broken("save/test-missing.json", std::ios::binary);
            broken << "no-json";
        }
        Profile abandoned;
        expect(!loadProfile(abandoned, "save/test-missing.json", catalog).empty() && !abandoned.hasChicken, "sin copia, el perfil dañado no se usa");
    }

    const auto started = std::chrono::steady_clock::now();
    int capped = 0;
    int finished = 0;
    PcgRng sim(123456789ULL);
    int badLife = 0;
    int badPp = 0;
    for (int i = 0; i < 100000; ++i) {
        const Trainer& trainer = catalog.trainers()[static_cast<std::size_t>(i % catalog.trainers().size())];
        Chicken player = bird("Probador", "normal", 220, 28, 12, 18, {"picotazo", "grito", "picotazo_doble"});
        Chicken enemy = trainer.chicken;
        enemy.currentHp = enemy.hp;
        Battle battle(catalog, sim, player, enemy, &trainer);
        battle.setRecordCues(false);
        int steps = 0;
        while (battle.active() && steps < 500) {
            ++steps;
            if (battle.fighter(0).action.empty()) {
                bool picked = false;
                for (const std::string& id : battle.fighter(0).abilities) {
                    const auto pp = battle.fighter(0).pp.find(id);
                    if (pp != battle.fighter(0).pp.end() && pp->second > 0 && battle.selectAbility(0, id)) {
                        picked = true;
                        break;
                    }
                }
                if (!picked && battle.active() && battle.fighter(0).action.empty()) battle.selectTimeout(0);
            }
            if (battle.active() && battle.fighter(1).action.empty()) battle.chooseNpc(1);
        }
        if (battle.active()) ++capped;
        else ++finished;
        if (battle.fighter(0).hp < 0 || battle.fighter(1).hp < 0) ++badLife;
        for (int side = 0; side < 2; ++side) {
            for (const auto& [id, pp] : battle.fighter(side).pp) {
                (void)id;
                if (pp < 0) ++badPp;
            }
        }
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
    expect(badLife == 0, "la vida no es negativa");
    expect(badPp == 0, "los PP no son negativos");
    expect(finished == 100000 && capped == 0, "los 100000 combates terminan sin usar el tope");
    std::cout << "Simulación: " << finished << " finales, " << capped << " topes, " << elapsed << " ms\n";

    {
        const auto photoStarted = std::chrono::steady_clock::now();
        PcgRng photoRng(123456789ULL);
        for (int i = 0; i < 1000; ++i) {
            const Trainer& trainer = catalog.trainers()[static_cast<std::size_t>(i % catalog.trainers().size())];
            Chicken player = bird("Probador", "normal", 220, 28, 12, 18, {"picotazo", "grito", "picotazo_doble"});
            Chicken enemy = trainer.chicken;
            enemy.currentHp = enemy.hp;
            Battle battle(catalog, photoRng, player, enemy, &trainer);
            int steps = 0;
            while (battle.active() && steps < 500) {
                ++steps;
                if (battle.fighter(0).action.empty()) {
                    bool picked = false;
                    for (const std::string& id : battle.fighter(0).abilities) {
                        const auto pp = battle.fighter(0).pp.find(id);
                        if (pp != battle.fighter(0).pp.end() && pp->second > 0 && battle.selectAbility(0, id)) {
                            picked = true;
                            break;
                        }
                    }
                    if (!picked && battle.active() && battle.fighter(0).action.empty()) battle.selectTimeout(0);
                }
                if (battle.active() && battle.fighter(1).action.empty()) battle.chooseNpc(1);
            }
        }
        const auto photoMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - photoStarted).count();
        std::cout << "Con fotos: 1000 combates en " << photoMs << " ms\n";
    }

    DemoRoster demo;
    const std::string demoError = loadDemo(demo, "data/demo.json", catalog);
    expect(demoError.empty(), demoError.empty() ? "carga la demo" : demoError);
    expect(demo.trainers.size() == 5, "la demo tiene cinco entrenadores");
    if (demo.trainers.size() == 5 && demoError.empty()) {
        const int levels[] = {10, 13, 17, 21, 25};
        const double hp[] = {100, 130, 160, 190, 220};
        const double atk[] = {8, 12, 16, 20, 25};
        const double def[] = {5, 8, 10, 14, 18};
        const double spd[] = {8, 12, 16, 20, 25};
        expect(demo.player.level == 50 && demo.player.hp == 300 && demo.player.atk == 65 && demo.player.def == 30 && demo.player.spd == 40, "el jugador legendario trae sus estadísticas");
        expect(demo.player.abilities.size() == 3, "el jugador tiene tres habilidades");
        for (int i = 0; i < 5; ++i) {
            const Chicken& chicken = demo.trainers[static_cast<std::size_t>(i)].chicken;
            expect(chicken.level == levels[i] && chicken.hp == hp[i] && chicken.atk == atk[i] && chicken.def == def[i] && chicken.spd == spd[i], "el rival " + std::to_string(i + 1) + " trae sus estadísticas");
            expect(chicken.abilities.size() == 3 && !demo.trainers[static_cast<std::size_t>(i)].dialogue.empty(), "el rival tiene habilidades y diálogo");
            for (const std::string& id : chicken.abilities) expect(catalog.findAbility(id) != nullptr, "la habilidad del rival existe");
        }
        CampaignProgress progress;
        progress.active = true;
        expect(trainerGate(progress, 0, 5) == TrainerGate::Open && trainerGate(progress, 1, 5) == TrainerGate::Locked, "solo el primero está abierto");
        progress.cleared = 2;
        expect(trainerGate(progress, 1, 5) == TrainerGate::Beaten && trainerGate(progress, 2, 5) == TrainerGate::Open, "vencer abre al siguiente");
        progress.cleared = 5;
        progress.complete = true;
        expect(trainerGate(progress, 4, 5) == TrainerGate::Beaten && trainerGate(progress, 0, 5) != TrainerGate::Open, "al completar no queda un combate abierto");
        Chicken healed = demo.player;
        healed.currentHp = 40;
        prepareDemoBattle(healed);
        expect(healed.currentHp == healed.hp, "la demo llena la vida antes del combate");

        Profile stored;
        stored.hasChicken = true;
        stored.chicken = demo.player;
        stored.campaign.active = true;
        stored.campaign.cleared = 3;
        stored.campaign.complete = false;
        stored.items = demo.items;
        expect(saveProfile(stored, "save/test-campaign.json").empty(), "guarda la campaña");
        Profile loadedCampaign;
        expect(loadProfile(loadedCampaign, "save/test-campaign.json", catalog).empty() && loadedCampaign.campaign.cleared == 3 && loadedCampaign.campaign.active, "el perfil conserva el progreso");

        auto threatOf = [](const Ability& ability) {
            switch (ability.kind) {
            case AbilityKind::Double: return ability.damagePercent.value_or(0.6) * 2.0;
            case AbilityKind::Drain: return ability.damagePercent.value_or(0.8);
            case AbilityKind::Debuff: return ability.damagePercent.value_or(0.5);
            case AbilityKind::Damage: return ability.damagePercent.value_or(1.0);
            case AbilityKind::Buff: return ability.damagePercent.value_or(0.0);
            case AbilityKind::Estado: return ability.damagePercent.value_or(0.0);
            }
            return 0.0;
        };
        struct Tally {
            int fights = 0;
            int wins = 0;
            long long turns = 0;
            double damage = 0;
        };
        Tally tally[5];
        int clearedRuns = 0;
        PcgRng campaignRng(20261202ULL);
        const auto campaignStarted = std::chrono::steady_clock::now();
        for (int run = 0; run < 10000; ++run) {
            Chicken player = demo.player;
            prepareDemoBattle(player);
            bool cleared = true;
            for (int index = 0; index < 5; ++index) {
                Chicken enemy = demo.trainers[static_cast<std::size_t>(index)].chicken;
                enemy.currentHp = enemy.hp;
                const double startedHp = player.currentHp;
                Battle battle(catalog, campaignRng, player, enemy, &demo.trainers[static_cast<std::size_t>(index)]);
                battle.setRecordCues(false);
                int steps = 0;
                while (battle.active() && steps < 500) {
                    ++steps;
                    if (battle.fighter(0).action.empty()) {
                        std::string best;
                        double bestThreat = -1;
                        for (const std::string& id : battle.fighter(0).abilities) {
                            const auto pp = battle.fighter(0).pp.find(id);
                            if (pp == battle.fighter(0).pp.end() || pp->second <= 0) continue;
                            const Ability* ability = catalog.findAbility(id);
                            const double threat = ability ? threatOf(*ability) : 0;
                            if (threat > bestThreat) {
                                bestThreat = threat;
                                best = id;
                            }
                        }
                        if (best.empty() || !battle.selectAbility(0, best)) {
                            if (battle.active() && battle.fighter(0).action.empty()) battle.selectTimeout(0);
                        }
                    }
                    if (battle.active() && battle.fighter(1).action.empty()) battle.chooseNpc(1);
                }
                Tally& row = tally[index];
                ++row.fights;
                row.turns += battle.round();
                row.damage += std::max(0.0, startedHp - std::max(0.0, battle.fighter(0).hp));
                if (!battle.active() && battle.winner() == 0) {
                    ++row.wins;
                    std::map<std::string, int> bag;
                    Chicken sheet = player;
                    battle.applyOutcome(sheet, bag);
                    player = sheet;
                    prepareDemoBattle(player);
                } else {
                    cleared = false;
                    break;
                }
            }
            if (cleared) ++clearedRuns;
        }
        const auto campaignMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - campaignStarted).count();
        std::cout << "Campaña: " << clearedRuns << "/10000 completas, " << campaignMs << " ms\n";
        for (int i = 0; i < 5; ++i) {
            const double rate = tally[i].fights > 0 ? static_cast<double>(tally[i].wins) / tally[i].fights : 0;
            const double turns = tally[i].fights > 0 ? static_cast<double>(tally[i].turns) / tally[i].fights : 0;
            const double damage = tally[i].fights > 0 ? tally[i].damage / tally[i].fights : 0;
            std::cout << "  Rival " << (i + 1) << ": " << tally[i].wins << "/" << tally[i].fights
                      << "  " << (rate * 100.0) << "%  turnos " << turns << "  daño " << damage << "\n";
            expect(rate > 0.95, "el rival " + std::to_string(i + 1) + " se gana más del 95 % atacando");
        }
    }

    float scale = 1, originX = 0, originY = 0;
    fitView(1280, 720, 1280, 720, scale, originX, originY);
    expect(std::abs(scale - 1.f) < 0.001f && originX == 0.f && originY == 0.f, "1280x720 conserva la escala");
    fitView(1920, 1080, 1280, 720, scale, originX, originY);
    expect(std::abs(scale - 1.5f) < 0.001f, "1920x1080 escala en proporcion");
    fitView(800, 720, 1280, 720, scale, originX, originY);
    expect(std::abs(scale - (800.f / 1280.f)) < 0.001f, "un ancho menor reduce todo el lienzo");

    {
        Chicken mouseHero = bird("Raton", "normal", 80, 30, 5, 30, {"picotazo"});
        Chicken sack = bird("Saco", "normal", 1, 1, 0, 1, {"grito"});
        Profile profile;
        profile.hasChicken = true;
        profile.chicken = mouseHero;
        Battle battle(catalog, quiet, mouseHero, sack, nullptr);
        BattleScreen screen;
        screen.start(catalog, battle, profile, mouseHero, sack);
        screen.click(500, 490);
        screen.click(500, 340);
        int guard = 0;
        while (screen.busy() && guard < 4000) {
            screen.update(0.05);
            ++guard;
        }
        expect(!screen.busy() && screen.showingResult() && battle.winner() == 0, "un clic de raton cierra el combate con el motor");
        expect(screen.hpView(1).hp <= 0.01 && profile.chicken.wins == 1, "la barra y la ficha salen del motor");
    }
    {
        Chicken healHero = bird("Curado", "normal", 80, 5, 5, 30, {"picotazo"});
        healHero.currentHp = 20;
        Chicken wall = bird("Muro", "normal", 200, 0, 50, 1, {"picotazo"});
        int healIndex = 0;
        std::string healId;
        for (const BattleItem& item : catalog.settings().battleItems) {
            if (item.stat == "hp") {
                healId = item.item;
                break;
            }
            ++healIndex;
        }
        expect(!healId.empty(), "hay pocion de vida");
        Profile profile;
        profile.chicken = healHero;
        profile.hasChicken = true;
        profile.items[healId] = 1;
        Battle battle(catalog, quiet, healHero, wall, nullptr);
        BattleScreen screen;
        screen.start(catalog, battle, profile, healHero, wall);
        screen.click(700, 490);
        screen.click(500, 340.f + static_cast<float>(healIndex) * 48.f);
        int guard = 0;
        while (screen.busy() && guard < 4000) {
            screen.update(0.05);
            ++guard;
        }
        expect(profile.items[healId] == 0, "el objeto se gasta por el motor");
        expect(std::abs(screen.hpView(0).hp - battle.fighter(0).hp) < 0.01, "la cura visible es la vida del motor");
    }

    AnimClip sample{{2, 5, 3}, 0.1f};
    expect(animFrame(sample, 0.0, true) == 2, "el primer fotograma es el del clip");
    expect(animFrame(sample, 0.25, true) == 3, "el tiempo elige el fotograma");
    expect(animFrame(sample, 5.0, false) == 3, "sin bucle se queda en el ultimo");
    Presentation presentation;
    expect(presentation.load("assets/presentation.json", nullptr), "el manifiesto de presentacion se lee");
    {
        std::string jsonError;
        const int dataFiles = auditJsonFiles(dataRoot(), jsonError);
        expect(jsonError.empty() && dataFiles > 40, jsonError.empty() ? "los JSON de data se leen" : jsonError);
        const int assetFiles = auditJsonFiles(assetsRoot(), jsonError);
        expect(jsonError.empty() && assetFiles >= 1, jsonError.empty() ? "los JSON de assets se leen" : jsonError);
        UserSettings prefs;
        prefs.master = 0.f;
        prefs.music = 0.4f;
        prefs.effects = 0.2f;
        prefs.width = 1600;
        prefs.height = 900;
        expect(saveUserSettings(prefs, "save/test-settings.json"), "guarda los ajustes");
        const UserSettings back = loadUserSettings("save/test-settings.json", 0.45f, 0.8f);
        expect(!back.fullscreen && back.width == 1600 && back.height == 900 && back.master == 0.f && std::abs(back.music - 0.4f) < 0.001f && back.language == "es", "los ajustes vuelven igual");
        prefs.language = "en";
        expect(saveUserSettings(prefs, "save/test-settings-lang.json"), "guarda el idioma");
        const UserSettings english = loadUserSettings("save/test-settings-lang.json", 0.45f, 0.8f);
        expect(english.language == "en" && english.width == 1600, "el idioma vuelve en ingles");
        loadLocale(dataRoot() / "locale" / "en.json");
        setLanguage(Language::English);
        expect(std::string(tr("Jugar", "Play")) == "Play", "el menu pasa a ingles");
        expect(shown("abilities", "picotazo", "label", "Picotazo") == "Peck", "la habilidad pasa a ingles");
        expect(shownLine("demo_tito", 0, "hola").find("Tito Ramos") != std::string::npos, "el dialogo pasa a ingles");
        setLanguage(Language::Spanish);
        expect(std::string(tr("Jugar", "Play")) == "Jugar", "el espanol sigue igual");
        expect(shown("abilities", "picotazo", "label", "Picotazo") == "Picotazo", "en espanol el catalogo no cambia");
        {
            std::ofstream broken("save/test-settings-bad.json", std::ios::binary);
            broken << "{";
        }
        const UserSettings muted = loadUserSettings("save/test-settings-bad.json", 0.45f, 0.8f);
        expect(muted.master == 0.f && muted.width == 1280 && muted.language == "es" && std::abs(muted.music - 0.45f) < 0.001f, "un ajuste ilegible arranca en silencio");
    }
    expect(presentation.sound("menu").find("menu.wav") != std::string::npos, "la musica de menu esta declarada");
    expect(std::abs(presentation.displayScale() - 2.f) < 0.01f, "el sprite se muestra al doble");

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Audio audio;
    const bool audioOpen = audio.open();
    expect(!audio.playEffect("assets/sounds/no-existe.wav"), "un efecto ausente no rompe el audio");
    if (audioOpen) {
        audio.setMusicVolume(0.25f);
        audio.setEffectVolume(0.6f);
        expect(std::abs(audio.musicVolume() - 0.25f) < 0.001f && std::abs(audio.effectVolume() - 0.6f) < 0.001f, "musica y efectos tienen volumen propio");
        if (!presentation.sound("select").empty()) expect(audio.playEffect(presentation.sound("select")), "el efecto provisional suena");
    }
    audio.close();
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = DefWindowProcW;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"GallimonGfxTest";
    RegisterClassW(&windowClass);
    HWND window = CreateWindowW(L"GallimonGfxTest", L"prueba", WS_OVERLAPPEDWINDOW, 0, 0, 1280, 720, nullptr, nullptr, windowClass.hInstance, nullptr);
    expect(window != nullptr, "la ventana de prueba existe");
    Renderer renderer;
    expect(renderer.create(window), "Direct2D arranca");
    Presentation drawn;
    expect(drawn.load("assets/presentation.json", &renderer), "los sprites se suben una vez");
    const SpriteSet* luz = drawn.actor("", "luz", true);
    const SpriteSet* front = drawn.actor("gallo_legendario", "luz", false);
    expect(luz != nullptr && luz->usable() && luz->frameW == 128 && luz->frameH == 128, "el gallo de luz mide 128");
    expect(front != nullptr && front->usable() && front->sheet != luz->sheet, "cada especie tiene su frente");
    const AnimClip* attack = luz ? drawn.clip(*luz, "attack2") : nullptr;
    expect(attack != nullptr && attack->frames.size() == 4, "el ataque doble tiene fotogramas");
    const int again = renderer.loadImage((std::filesystem::path("assets") / "backgrounds" / "campo.png").string());
    expect(again >= 0 && again == renderer.loadImage((std::filesystem::path("assets") / "backgrounds" / "campo.png").string()), "la imagen no se vuelve a cargar");
    expect(renderer.loadImage("assets/sprites/no-existe.png") < 0, "una imagen ausente no rompe el dibujo");
    expect(renderer.loadImage("assets/sprites/no-existe.png") < 0, "el fallo de imagen queda en la cache");
    const auto drawStart = std::chrono::steady_clock::now();
    for (int frame = 0; frame < 60; ++frame) {
        renderer.begin();
        renderer.clear(Color{0.05f, 0.05f, 0.05f, 1});
        renderer.fillRect(10, 10, 200, 40, Color{0.7f, 0.05f, 0.05f, 1}, 8);
        renderer.drawText("Gallimon", 10, 10, 200, 40, Color{1, 1, 1, 1}, 18, true, true);
        if (luz && luz->sheet >= 0) renderer.drawImage(luz->sheet, 20, 80, 256, 256, 1, 0, 0, 128, 128, false);
        renderer.end();
    }
    const auto drawMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - drawStart).count();
    renderer.discardDevice();
    expect(renderer.resize(0, 0), "minimizar no tira el programa");
    expect(!renderer.begin(), "minimizado no presenta");
    expect(renderer.resize(1280, 720), "al volver hay objetivo");
    const auto soakStart = std::chrono::steady_clock::now();
    int drawnFrames = 0;
    for (int frame = 0; frame < 600; ++frame) {
        if (!renderer.begin()) continue;
        renderer.clear(Color{0.05f, 0.05f, 0.05f, 1});
        if (luz && luz->sheet >= 0) renderer.drawImage(luz->sheet, 20, 80, 256, 256, 1, static_cast<float>((frame % 14) * 128), 0, 128, 128, false);
        renderer.end();
        ++drawnFrames;
    }
    const auto soakMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - soakStart).count();
    expect(drawnFrames == 600, "se sostienen 600 fotogramas tras soltar el dispositivo");
    std::cout << "Estabilidad grafica: " << drawnFrames << " fotogramas en " << soakMs << " ms\n";
    renderer.shutdown();
    expect(renderer.create(window), "Direct2D se puede crear otra vez");
    renderer.shutdown();
    expect(!renderer.alive(), "el objetivo grafico se suelta");
    DestroyWindow(window);
    CoUninitialize();
    std::cout << "Dibujo: 60 fotogramas en " << drawMs << " ms\n";

    auto drain = [](gallimon::BattleScreen& screen) {
        int guard = 0;
        while (screen.busy() && guard < 8000) {
            screen.update(0.05);
            ++guard;
        }
        return guard < 8000;
    };
    {
        gallimon::PcgRng rng(3);
        gallimon::Chicken clockBird = bird("Reloj", "normal", 400, 20, 20, 40, {"picotazo"});
        gallimon::Chicken wall = bird("Muro", "normal", 800, 5, 30, 1, {"picotazo"});
        gallimon::Profile profile;
        profile.hasChicken = true;
        profile.chicken = clockBird;
        gallimon::Battle battle(catalog, rng, clockBird, wall, nullptr);
        gallimon::BattleScreen screen;
        screen.start(catalog, battle, profile, clockBird, wall);
        const double full = screen.selectionTimer();
        for (int i = 0; i < 20; ++i) screen.update(0.1);
        expect(screen.selectionTimer() < full - 1.0, "el contador baja durante la selección");
        const double mid = screen.selectionTimer();
        screen.setTimerHold(true);
        for (int i = 0; i < 10; ++i) screen.update(0.1);
        expect(std::abs(screen.selectionTimer() - mid) < 0.001, "la transición no gasta el contador");
        screen.setTimerHold(false);
        screen.click(500, 490);
        screen.click(500, 340);
        expect(drain(screen), "la animación del turno termina");
        expect(battle.active() && std::abs(screen.selectionTimer() - full) < 0.001, "el contador vuelve a 30 al siguiente turno");
        for (int i = 0; i < 15; ++i) screen.update(0.1);
        const double second = screen.selectionTimer();
        expect(second < full - 1.0, "el segundo turno vuelve a contar desde 30");
        screen.setPaused(true);
        for (int i = 0; i < 10; ++i) screen.update(0.1);
        expect(std::abs(screen.selectionTimer() - second) < 0.001 && screen.busy() == false, "la pausa congela el contador");
        screen.setPaused(false);
        screen.update(0.1);
        expect(screen.selectionTimer() < second, "al continuar el contador sigue donde estaba");
        screen.click(500, 490);
        screen.click(500, 340);
        screen.setPaused(true);
        const bool wasBusy = screen.busy();
        for (int i = 0; i < 8; ++i) screen.update(0.1);
        expect(wasBusy && screen.busy(), "la pausa congela la animación");
        screen.setPaused(false);
        expect(drain(screen) && std::abs(screen.selectionTimer() - full) < 0.001, "el tercer turno también reinicia el contador");
        screen.setSelectionTimer(0.05);
        screen.update(0.1);
        expect(screen.busy(), "al llegar a 0 se elige la acción automática");
        expect(drain(screen) && battle.active(), "la acción automática no rompe el combate");
    }
    {
        gallimon::PcgRng rng(5);
        gallimon::Chicken buffBird = bird("Bravo", "normal", 300, 30, 20, 40, {"grito"});
        gallimon::Chicken wall = bird("Muro", "normal", 800, 5, 20, 1, {"grito"});
        gallimon::Profile profile;
        profile.hasChicken = true;
        profile.chicken = buffBird;
        gallimon::Battle battle(catalog, rng, buffBird, wall, nullptr);
        gallimon::BattleScreen screen;
        screen.start(catalog, battle, profile, buffBird, wall);
        expect(screen.shownSide(0).buffAtk == 0 && screen.shownSide(0).ailments.empty(), "un combate nuevo abre sin modificadores");
        screen.click(500, 490);
        screen.click(500, 340);
        expect(drain(screen), "el buff se anima");
        expect(screen.shownSide(0).buffAtk > 0 && battle.fighter(0).statChanges.at("atk") > 0, "el buff se ve durante el combate");
        gallimon::Chicken clean = bird("Limpio", "luz", 300, 40, 20, 30, {"picotazo"});
        gallimon::Battle next(catalog, rng, clean, wall, nullptr);
        screen.start(catalog, next, profile, clean, wall);
        expect(screen.shownSide(0).buffAtk == 0 && screen.shownSide(0).buffDef == 0 && screen.shownSide(0).buffSpd == 0, "el combate nuevo no hereda buffs");
        expect(screen.shownSide(1).buffAtk == 0 && screen.shownSide(0).ailments.empty() && screen.shownSide(1).ailments.empty(), "el combate nuevo no hereda estados");
        expect(std::abs(screen.shownSide(0).atk - clean.atk) < 0.01, "el HUD enseña el ataque permanente");
        auto shot = next.capture();
        shot.player.ailments["miedo"] = gallimon::Ailment{3, 1, false};
        shot.player.statChanges["def"] = -2;
        shot.round = 4;
        shot.player.hp = 120;
        shot.player.pp["picotazo"] = 6;
        next.restore(shot);
        screen.start(catalog, next, profile, clean, wall);
        screen.setSelectionTimer(11);
        expect(screen.shownSide(0).ailments.size() == 1 && screen.shownSide(0).buffDef == -2, "el guardado pinta los estados desde el primer fotograma");
        expect(std::abs(screen.shownSide(0).hp - 120) < 0.01 && screen.shownSide(0).pp.at("picotazo") == 6, "la vida y los PP restaurados salen en el HUD");
        expect(std::abs(screen.selectionTimer() - 11) < 0.001 && next.round() == 4, "el turno y el contador restaurados coinciden");
        gallimon::Battle fresh(catalog, rng, clean, wall, nullptr);
        screen.start(catalog, fresh, profile, clean, wall);
        expect(screen.shownSide(0).ailments.empty() && screen.shownSide(0).buffDef == 0, "al empezar otro combate se borran los estados restaurados");
    }
    {
        const std::filesystem::path kept = "save/profile.json";
        const bool hadProfile = std::filesystem::exists(kept);
        const auto keptSize = hadProfile ? std::filesystem::file_size(kept) : 0;
        const std::filesystem::path dir = "save/test-slots";
        const std::filesystem::path legacyDir = "save/test-migrate";
        std::filesystem::remove_all(dir);
        std::filesystem::remove_all(legacyDir);
        gallimon::PcgRng rng(9);
        gallimon::Chicken saveBird = bird("Alfa", "luz", 300, 40, 20, 30, {"grito"});
        saveBird.level = 8;
        gallimon::Chicken wall = bird("Muro", "normal", 900, 5, 20, 1, {"grito"});
        gallimon::Profile profile;
        profile.hasChicken = true;
        profile.chicken = saveBird;
        profile.items["vida"] = 3;
        profile.campaign.active = true;
        profile.campaign.cleared = 2;
        gallimon::Battle battle(catalog, rng, saveBird, wall, nullptr);
        battle.selectAbility(0, "grito");
        battle.chooseNpc(1);
        const auto shot = battle.capture();
        const std::uint64_t state = rng.state();
        const int probe = rng.nextInt(1, 100000);
        gallimon::SaveGame alfa;
        alfa.id = "alfa";
        alfa.name = "Alfa";
        alfa.playSeconds = 125;
        alfa.updated = "2026-12-02 15:04";
        alfa.trainer = "Rival dos";
        alfa.profile = profile;
        alfa.hasBattle = true;
        alfa.battle = shot;
        alfa.fightIndex = 1;
        alfa.timer = 18;
        alfa.rng = state;
        expect(gallimon::writeSave(dir, alfa).empty(), "se guarda la primera partida");
        gallimon::SaveGame beta = alfa;
        beta.id = "beta";
        beta.name = "Beta";
        beta.playSeconds = 40;
        beta.hasBattle = false;
        beta.profile.chicken.name = "Beta";
        beta.profile.chicken.level = 3;
        beta.trainer = "Ninguno";
        expect(gallimon::writeSave(dir, beta).empty(), "se guarda la segunda partida");
        std::vector<gallimon::SaveGame> listed;
        expect(gallimon::listSaves(dir, listed, catalog).empty() && listed.size() == 2, "se listan las dos partidas");
        expect(gallimon::formatPlayTime(125) == "2 min 5 s", "el tiempo jugado se lee en minutos");
        gallimon::SaveGame loaded;
        expect(gallimon::readSave(dir, "alfa", loaded, catalog).empty(), "se carga la primera partida");
        expect(loaded.name == "Alfa" && loaded.profile.chicken.level == 8 && loaded.trainer == "Rival dos", "nombre, nivel y entrenador vuelven");
        expect(loaded.updated == "2026-12-02 15:04" && std::abs(loaded.playSeconds - 125) < 0.001, "fecha y tiempo vuelven");
        expect(loaded.profile.items.at("vida") == 3 && loaded.hasBattle && loaded.battle.round == shot.round, "inventario y turno vuelven");
        expect(std::abs(loaded.battle.player.hp - shot.player.hp) < 0.01 && loaded.battle.player.pp.at("grito") == shot.player.pp.at("grito"), "vida y PP del combate vuelven");
        expect(loaded.battle.player.statChanges.at("atk") == shot.player.statChanges.at("atk"), "el buff guardado vuelve");
        gallimon::PcgRng resumed(1);
        resumed.setState(loaded.rng);
        expect(resumed.nextInt(1, 100000) == probe, "el generador aleatorio continúa");
        gallimon::Battle restored(catalog, resumed, saveBird, wall, nullptr);
        restored.restore(loaded.battle);
        expect(restored.round() == shot.round && std::abs(restored.fighter(0).hp - shot.player.hp) < 0.01, "el combate restaurado conserva la vida y el turno");
        expect(gallimon::removeSave(dir, "beta").empty(), "se elimina una partida");
        expect(gallimon::listSaves(dir, listed, catalog).empty() && listed.size() == 1 && listed[0].id == "alfa", "eliminar una no borra las otras");
        expect(gallimon::readSave(dir, "alfa", loaded, catalog).empty() && loaded.profile.chicken.name == "Alfa", "la partida restante sigue igual");
        alfa.playSeconds = 10;
        expect(gallimon::writeSave(dir, alfa).empty(), "el primer guardado deja copia");
        alfa.playSeconds = 22;
        expect(gallimon::writeSave(dir, alfa).empty(), "el segundo guardado conserva la copia anterior");
        {
            std::ofstream broken((dir / "slot-alfa.json").string(), std::ios::binary | std::ios::trunc);
            broken << "{";
        }
        expect(gallimon::readSave(dir, "alfa", loaded, catalog).empty() && std::abs(loaded.playSeconds - 10) < 0.001, "una partida dañada recupera su propia copia");
        gallimon::Profile legacyProfile = profile;
        legacyProfile.chicken.name = "Legado";
        std::filesystem::create_directories(legacyDir);
        expect(gallimon::saveProfile(legacyProfile, (legacyDir / "profile.json").string()).empty(), "se prepara un perfil antiguo");
        std::string created;
        expect(gallimon::importLegacyProfile(legacyDir / "profile.json", legacyDir / "slots", catalog, created).empty() && created == "legacy", "el perfil antiguo entra como partida");
        gallimon::SaveGame migrated;
        expect(gallimon::readSave(legacyDir / "slots", created, migrated, catalog).empty() && migrated.profile.chicken.name == "Legado", "la migración conserva el nombre");
        gallimon::Profile still;
        expect(gallimon::loadProfile(still, (legacyDir / "profile.json").string(), catalog).empty() && still.chicken.name == "Legado", "el perfil antiguo no se borra");
        std::string repeated;
        expect(gallimon::importLegacyProfile(legacyDir / "profile.json", legacyDir / "slots", catalog, repeated).empty() && repeated.empty(), "la migración no duplica la partida");
        std::filesystem::remove_all(dir);
        std::filesystem::remove_all(legacyDir);
        if (hadProfile) expect(std::filesystem::file_size(kept) == keptSize, "profile.json del jugador no cambia");
    }

    {
        gallimon::Presentation moves;
        expect(moves.load("assets/presentation.json", nullptr), "los clips se leen sin dibujar");
        auto fight = [&](gallimon::QueueRng& rng, const gallimon::Chicken& hero, const gallimon::Chicken& wall) {
            gallimon::Profile profile;
            profile.hasChicken = true;
            profile.chicken = hero;
            auto battle = std::make_unique<gallimon::Battle>(catalog, rng, hero, wall, nullptr);
            auto screen = std::make_unique<gallimon::BattleScreen>();
            screen->bindAv(&moves, nullptr);
            return std::tuple<std::unique_ptr<gallimon::Battle>, std::unique_ptr<gallimon::BattleScreen>, gallimon::Profile>{
                std::move(battle), std::move(screen), std::move(profile)};
        };
        gallimon::Chicken wall = bird("Muro", "normal", 900, 1, 20, 1, {"grito"});
        {
            gallimon::QueueRng rng;
            gallimon::Chicken hero = bird("Golpe", "normal", 300, 20, 20, 40, {"picotazo"});
            auto [battle, screen, profile] = fight(rng, hero, wall);
            screen->start(catalog, *battle, profile, hero, wall);
            expect(screen->clipName(0) == "idle" && screen->clipName(1) == "idle", "el combate empieza en reposo");
            screen->update(0.05);
            screen->update(0.05);
            expect(screen->clipName(0) == "idle" && screen->clipTime(0) > 0.09, "el reposo avanza en bucle");
            screen->click(500, 490);
            screen->click(500, 340);
            expect(reachClip(*screen, 0, "attack"), "un ataque simple usa attack");
            const double started = screen->clipTime(0);
            screen->update(0.05);
            expect(screen->clipName(0) == "attack" && screen->clipTime(0) > started, "el primer fotograma no corta el ataque");
            expect(reachClip(*screen, 1, "hurt"), "quien recibe daño usa hurt");
            expect(finishClip(*screen, 1, "hurt") && screen->clipName(1) == "idle", "hurt vuelve a reposo");
            expect(screen->clipName(0) == "attack", "el atacante sigue su clip mientras el otro ya reposa");
            const double frozen = screen->clipTime(0);
            const std::string frozenName = screen->clipName(0);
            screen->setPaused(true);
            for (int i = 0; i < 6; ++i) screen->update(0.1);
            expect(screen->clipName(0) == frozenName && std::abs(screen->clipTime(0) - frozen) < 1e-9, "la pausa conserva el fotograma");
            expect(screen->clipName(1) == "idle", "la pausa no cambia al otro gallo");
            screen->setPaused(false);
            expect(finishClip(*screen, 0, "attack") && screen->clipName(0) == "idle" && screen->clipTime(0) < 0.051, "attack vuelve a reposo desde cero");
            int guard = 0;
            while (screen->busy() && guard < 800) {
                screen->update(0.05);
                ++guard;
            }
            expect(!screen->busy() && screen->clipName(0) == "idle" && screen->clipName(1) == "idle", "al acabar el turno los dos reposan");
            screen->click(500, 490);
            screen->click(500, 340);
            expect(reachClip(*screen, 0, "attack"), "el turno siguiente vuelve a atacar");
            expect(finishClip(*screen, 0, "attack") && screen->clipName(0) == "idle", "el segundo ataque también vuelve a reposo");
            gallimon::Battle next(catalog, rng, hero, wall, nullptr);
            screen->start(catalog, next, profile, hero, wall);
            expect(screen->clipName(0) == "idle" && screen->clipName(1) == "idle" && screen->clipTime(0) == 0 && screen->clipTime(1) == 0, "un combate nuevo reinicia el reposo");
        }
        {
            gallimon::QueueRng rng;
            gallimon::Chicken hero = bird("Doble", "normal", 300, 20, 20, 40, {"picotazo_doble"});
            auto [battle, screen, profile] = fight(rng, hero, wall);
            screen->start(catalog, *battle, profile, hero, wall);
            screen->click(500, 490);
            screen->click(500, 340);
            expect(reachClip(*screen, 0, "attack2"), "el ataque doble usa attack2");
            expect(reachClip(*screen, 1, "hurt"), "el doble también hace hurt");
            expect(finishClip(*screen, 1, "hurt") && screen->clipName(1) == "idle" && screen->clipName(0) == "attack2", "attack2 termina sus fotogramas antes de reposar");
            expect(finishClip(*screen, 0, "attack2") && screen->clipName(0) == "idle", "attack2 vuelve a reposo al completar la secuencia");
        }
        {
            gallimon::QueueRng rng;
            rng.pushUnit(0.0);
            gallimon::Chicken hero = bird("Critico", "normal", 300, 20, 20, 40, {"picotazo"});
            auto [battle, screen, profile] = fight(rng, hero, wall);
            screen->start(catalog, *battle, profile, hero, wall);
            screen->click(500, 490);
            screen->click(500, 340);
            expect(reachClip(*screen, 0, "crit"), "el crítico usa crit");
            expect(finishClip(*screen, 0, "crit") && screen->clipName(0) == "idle", "crit vuelve a reposo");
        }
        {
            gallimon::QueueRng rng;
            gallimon::Chicken hero = bird("Cura", "normal", 300, 20, 20, 40, {"picotazo"});
            hero.currentHp = 40;
            int healIndex = 0;
            std::string healId;
            for (const gallimon::BattleItem& item : catalog.settings().battleItems) {
                if (item.stat == "hp") {
                    healId = item.item;
                    break;
                }
                ++healIndex;
            }
            gallimon::Profile profile;
            profile.hasChicken = true;
            profile.chicken = hero;
            profile.items[healId] = 1;
            gallimon::Battle battle(catalog, rng, hero, wall, nullptr);
            gallimon::BattleScreen screen;
            screen.bindAv(&moves, nullptr);
            screen.start(catalog, battle, profile, hero, wall);
            screen.click(700, 490);
            screen.click(500, 340.f + static_cast<float>(healIndex) * 48.f);
            expect(reachClip(screen, 0, "heal"), "la curación usa heal");
            expect(finishClip(screen, 0, "heal") && screen.clipName(0) == "idle", "heal vuelve a reposo");
        }
        {
            gallimon::QueueRng rng;
            gallimon::Chicken hero = bird("Drenaje", "luz", 300, 30, 10, 40, {"destello_curativo"});
            hero.currentHp = 80;
            auto [battle, screen, profile] = fight(rng, hero, wall);
            screen->start(catalog, *battle, profile, hero, wall);
            screen->click(500, 490);
            screen->click(500, 340);
            expect(reachClip(*screen, 0, "drain"), "el drenaje usa drain");
            int steps = 0;
            while (screen->clipName(1) == "hurt" && steps < 40) {
                screen->update(0.02);
                ++steps;
            }
            expect(screen->clipName(1) == "idle" && screen->clipName(0) == "drain", "el drenaje y el daño no comparten reloj");
            expect(finishClip(*screen, 0, "drain") && screen->clipName(0) == "idle", "drain vuelve a reposo");
        }
        {
            gallimon::QueueRng rng;
            gallimon::Chicken hero = bird("Buff", "normal", 300, 20, 20, 40, {"grito"});
            auto [battle, screen, profile] = fight(rng, hero, wall);
            screen->start(catalog, *battle, profile, hero, wall);
            screen->click(500, 490);
            screen->click(500, 340);
            expect(reachClip(*screen, 0, "buff"), "el buff usa buff");
            expect(finishClip(*screen, 0, "buff") && screen->clipName(0) == "idle", "buff vuelve a reposo");
        }
        {
            gallimon::QueueRng rng;
            gallimon::Chicken hero = bird("Debuff", "fuego", 300, 20, 10, 40, {"contagiar"});
            auto [battle, screen, profile] = fight(rng, hero, wall);
            screen->start(catalog, *battle, profile, hero, wall);
            screen->click(500, 490);
            screen->click(500, 340);
            expect(reachClip(*screen, 0, "debuff"), "el debuff usa debuff");
            expect(reachClip(*screen, 1, "hurt"), "el debuff con daño también hace hurt");
            expect(finishClip(*screen, 0, "debuff") && screen->clipName(0) == "idle", "debuff vuelve a reposo");
            if (screen->clipName(1) == "hurt") expect(finishClip(*screen, 1, "hurt") && screen->clipName(1) == "idle", "el hurt del debuff vuelve a reposo");
            else expect(screen->clipName(1) == "idle", "el hurt del debuff vuelve a reposo");
        }
        {
            gallimon::QueueRng rng;
            gallimon::Chicken hero = bird("Final", "normal", 300, 40, 20, 40, {"picotazo"});
            gallimon::Chicken sack = bird("Saco", "normal", 1, 1, 0, 1, {"grito"});
            auto [battle, screen, profile] = fight(rng, hero, sack);
            screen->start(catalog, *battle, profile, hero, sack);
            screen->click(500, 490);
            screen->click(500, 340);
            expect(reachClip(*screen, 1, "hurt"), "el golpe final empieza en hurt");
            expect(finishClip(*screen, 1, "hurt") && screen->clipName(1) == "faint", "un derrotado pasa a faint y no a reposo");
            for (int i = 0; i < 10; ++i) screen->update(0.1);
            expect(screen->clipName(1) == "faint", "faint no vuelve a reposo");
            int guard = 0;
            while (screen->busy() && guard < 800) {
                screen->update(0.05);
                ++guard;
            }
            expect(screen->showingResult() && screen->clipName(0) == "win" && screen->clipName(1) == "faint", "al terminar siguen victoria y derrota");
            const double winTime = screen->clipTime(0);
            screen->update(0.2);
            expect(screen->clipName(0) == "win" && screen->clipTime(0) > winTime && screen->clipName(1) == "faint", "la victoria sigue en bucle y el derrotado no reposa");
        }
    }

    std::cout << (failures == 0 ? "Pruebas correctas.\n" : "Pruebas con fallos: " + std::to_string(failures) + "\n");
    return failures == 0 ? 0 : 1;
}

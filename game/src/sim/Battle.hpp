#pragma once

#include "sim/Model.hpp"

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace gallimon {

class Catalog;
class Rng;

struct BattleLog {
    std::string text;
    std::string kind;
};

// Foto para la interfaz. No entra en el cálculo: se toma después de cada acción.
struct SideSnap {
    double hp = 1;
    double maxHp = 1;
    double atk = 0;
    double def = 0;
    double spd = 0;
    int buffAtk = 0;
    int buffDef = 0;
    int buffSpd = 0;
    std::map<std::string, int> pp;
    std::vector<std::pair<std::string, int>> ailments;
};

struct BattleCue {
    enum class Kind { Action, Gap, Banner };
    Kind kind = Kind::Action;
    int actor = 0;
    int hits = 0;
    std::string pose;
    double delta[2] = {};
    SideSnap snap[2];
    std::vector<BattleLog> lines;
};

struct BattleDrop {
    std::string item;
    std::string label;
    int qty = 0;
};

enum class TurnGate { None, Dead, Skip, Self };

struct TurnOpen {
    TurnGate gate = TurnGate::None;
    std::string status;
};

struct Blow {
    double damage = 0;
    double multiplier = 1;
    bool crit = false;
};

struct Ailment {
    int turns = 0;
    int value = 0;
    bool hold = false;
};

// Copia de combate. Las estadísticas de aquí mueren con la batalla.
struct Fighter {
    std::string name;
    std::string species;
    std::string tipo;
    double maxHp = 1;
    double hp = 1;
    double atk = 0;
    double def = 0;
    double spd = 0;
    std::vector<std::string> abilities;
    std::map<std::string, int> pp;
    std::map<std::string, int> statChanges;
    std::map<std::string, Ailment> ailments;
    std::string action;
    int itemsUsed = 0;
};

// Un combate. No tiene límite de turnos: ese tope vive solo en las pruebas.
class Battle {
public:
    Battle(const Catalog& catalog, Rng& rng, const Chicken& player, const Chicken& enemy, const Trainer* trainer);

    bool active() const { return active_; }
    int round() const { return round_; }
    int winner() const { return winner_; }
    const std::string& resultText() const { return resultText_; }
    const std::vector<BattleLog>& log() const { return log_; }
    const std::vector<BattleCue>& cues() const { return cues_; }
    // Las fotos son solo para la ventana. La simulación puede apagarlas sin tocar el cálculo.
    void setRecordCues(bool enabled) { recordCues_ = enabled; }
    const std::vector<BattleDrop>& drops() const { return drops_; }
    const Fighter& fighter(int side) const { return side_[side]; }
    // Foto del estado actual, para el HUD y para un guardado. No calcula daño.
    SideSnap preview(int side) const;
    struct BattleSnapshot {
        int round = 1;
        Fighter player;
        Fighter enemy;
    };
    BattleSnapshot capture() const;
    void restore(const BattleSnapshot& shot);
    // Quién resolvió primero en la última ronda. -1 si todavía no se resolvió.
    int firstActor() const { return firstActor_; }

    bool selectAbility(int side, const std::string& id);
    // Como el temporizador de Lua: usa la primera habilidad aunque tenga 0 PP.
    bool selectTimeout(int side);
    bool selectItem(int side, const std::string& item, std::map<std::string, int>& inventory);
    // Gasta el dado de 800..1800 y elige una habilidad con PP. Si no queda, usa cualquiera.
    void chooseNpc(int side);
    void surrender(int side);

    // Escribe victoria, derrota, XP y vida. No toca ATK, DEF ni SPD permanentes.
    bool applyOutcome(Chicken& chicken, std::map<std::string, int>& inventory);

private:
    const Catalog& catalog_;
    Rng& rng_;
    const Trainer* trainer_ = nullptr;
    Fighter side_[2];
    std::vector<BattleLog> log_;
    std::vector<BattleCue> cues_;
    bool recordCues_ = true;
    std::vector<BattleDrop> drops_;
    bool visualReady_ = false;
    int visualHits_ = 0;
    std::string visualPose_;
    double visualBefore_[2] = {};
    std::size_t visualLog_ = 0;
    std::string resultText_;
    int round_ = 0;
    int winner_ = -1;
    int firstActor_ = -1;
    bool active_ = true;
    bool outcomeApplied_ = false;
    int pendingSurrender_ = -1;

    void beginRound();
    void tryResolve();
    void resolveRound();
    void resolveAction(int attacker, int defender);
    void consumePp(int side);
    void finish(int winner);
    void addLog(const std::string& text, const std::string& kind, int attacker = -1);
    void armVisual(int hits, const char* pose);
    void commitVisual(int actor);
    void commitLines(std::size_t from, BattleCue::Kind kind);
    struct VisualArm;
    friend struct VisualArm;
    void applyAilment(int target, int source, const Ability& ability);
    void endFear(int side);
    void clearFear(int side);
    TurnOpen openTurn(int side);
    Blow strike(const Fighter& attacker, const Fighter& defender, const Ability& ability, double percent, bool bonus, bool crit, bool critBonus);
    const Ability* abilityOf(const std::string& id, Ability& fallback) const;
};

}

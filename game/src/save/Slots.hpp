#pragma once

#include "save/Profile.hpp"
#include "sim/Battle.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace gallimon {

class Catalog;

struct SaveGame {
    std::string id;
    std::string name;
    double playSeconds = 0;
    std::string updated;
    std::string trainer;
    Profile profile;
    bool hasBattle = false;
    Battle::BattleSnapshot battle;
    int fightIndex = 0;
    double timer = 30;
    std::uint64_t rng = 0;
};

std::string formatPlayTime(double seconds);
std::string listSaves(const std::filesystem::path& dir, std::vector<SaveGame>& out, const Catalog& catalog);
std::string writeSave(const std::filesystem::path& dir, const SaveGame& game);
std::string readSave(const std::filesystem::path& dir, const std::string& id, SaveGame& game, const Catalog& catalog);
std::string removeSave(const std::filesystem::path& dir, const std::string& id);
// Si no hay partidas y existe profile.json, crea una sin borrar el archivo original.
std::string importLegacyProfile(const std::filesystem::path& profileFile, const std::filesystem::path& dir, const Catalog& catalog, std::string& createdId);

}

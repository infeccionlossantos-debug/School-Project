#pragma once

#include "sim/Model.hpp"

#include <string>
#include <vector>

namespace gallimon {

class Catalog;

// Alineación de la demo. Sale de data/demo.json. El combate no la conoce.
struct DemoRoster {
    Chicken player;
    std::map<std::string, int> items;
    std::vector<Trainer> trainers;
};

enum class TrainerGate { Locked, Open, Beaten };

std::string loadDemo(DemoRoster& roster, const std::string& path, const Catalog& catalog);

// HP al máximo antes de cada combate de la demo. Los PP no viven en la ficha:
// cada combate nuevo los vuelve a leer de settings, que es la regla original.
void prepareDemoBattle(Chicken& chicken);

TrainerGate trainerGate(const CampaignProgress& progress, int index, int count);

}

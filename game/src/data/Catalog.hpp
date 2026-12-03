#pragma once

#include "sim/Model.hpp"

#include <string>

namespace gallimon {

class Rng;

class Catalog {
public:
    // Vacío si cargó. Si no, el texto del error.
    std::string load(const std::string& root);

    const Settings& settings() const { return settings_; }
    const Ability* findAbility(const std::string& id) const;
    const Species* findSpecies(const std::string& id) const;
    const Trainer* findTrainer(const std::string& id) const;

    const std::vector<std::string>& abilityOrder() const { return abilityOrder_; }
    const std::vector<std::string>& speciesOrder() const { return speciesOrder_; }
    const std::vector<Trainer>& trainers() const { return trainers_; }

    void addAbility(Ability ability);
    Chicken generate(const std::string& speciesId, Rng& rng) const;
    Chicken generateRandom(Rng& rng) const;
    std::string rarityLabel(const std::string& id) const;
    std::string typeLabel(const std::string& id) const;

    std::size_t abilityCount() const { return abilities_.size(); }
    std::size_t speciesCount() const { return species_.size(); }

private:
    Settings settings_;
    std::vector<std::string> abilityOrder_;
    std::vector<std::string> speciesOrder_;
    std::vector<Trainer> trainers_;
    std::map<std::string, Ability> abilities_;
    std::map<std::string, Species> species_;
};

}

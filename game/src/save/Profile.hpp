#pragma once

#include "json/Json.hpp"
#include "sim/Model.hpp"

#include <string>

namespace gallimon {

class Catalog;

Json profileToJson(const Profile& profile);
std::string profileFromJson(Profile& profile, const Json& json, const Catalog& catalog);
std::string saveProfile(const Profile& profile, const std::string& path);
std::string loadProfile(Profile& profile, const std::string& path, const Catalog& catalog);

}

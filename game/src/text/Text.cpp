#include "text/Text.hpp"

#include "json/Json.hpp"

#include <map>
#include <string>

namespace gallimon {
namespace {

Language language = Language::Spanish;
std::map<std::string, std::string> table;

void remember(const std::string& group, const Json& node) {
    if (!node.isObject()) return;
    for (const auto& [id, value] : node.object()) {
        if (value.isString()) {
            table[group + "/" + id + "/label"] = value.string();
            continue;
        }
        if (value.isArray()) {
            int index = 0;
            for (const Json& line : value.array()) {
                if (line.isString()) table[group + "/" + id + "/" + std::to_string(index)] = line.string();
                ++index;
            }
            continue;
        }
        if (!value.isObject()) continue;
        for (const auto& [field, inner] : value.object()) {
            if (inner.isString()) table[group + "/" + id + "/" + field] = inner.string();
        }
    }
}

}  // namespace

void setLanguage(Language next) { language = next; }

Language currentLanguage() { return language; }

void loadLocale(const std::filesystem::path& file) {
    table.clear();
    try {
        const Json json = Json::loadFile(file.string());
        if (!json.isObject()) return;
        for (const auto& [group, node] : json.object()) remember(group, node);
    } catch (const std::exception&) {
    }
}

const char* tr(const char* spanish, const char* english) {
    if (language == Language::English && english && english[0] != '\0') return english;
    return spanish ? spanish : "";
}

std::string shown(const std::string& group, const std::string& id, const std::string& field, const std::string& fallback) {
    if (language != Language::English) return fallback;
    const auto it = table.find(group + "/" + id + "/" + field);
    if (it == table.end() || it->second.empty()) return fallback;
    return it->second;
}

std::string shownLine(const std::string& trainerId, int index, const std::string& fallback) {
    return shown("dialogue", trainerId, std::to_string(index), fallback);
}

}  // namespace gallimon

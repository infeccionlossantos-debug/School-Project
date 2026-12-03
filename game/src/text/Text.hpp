#pragma once

#include <filesystem>
#include <string>

namespace gallimon {

enum class Language { Spanish, English };

void setLanguage(Language language);
Language currentLanguage();
void loadLocale(const std::filesystem::path& file);

// El primer texto es el español de siempre. El segundo es el mismo texto en inglés.
const char* tr(const char* spanish, const char* english);
std::string shown(const std::string& group, const std::string& id, const std::string& field, const std::string& fallback);
std::string shownLine(const std::string& trainerId, int index, const std::string& fallback);

}

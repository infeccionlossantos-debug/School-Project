#pragma once

#include <filesystem>
#include <string>

namespace gallimon {

struct UserSettings {
    bool fullscreen = false;
    int width = 1280;
    int height = 720;
    // El volumen general arranca en 0: la demo sigue en silencio hasta que se sube.
    float master = 0;
    float music = 0.45f;
    float effects = 0.8f;
    // "es" o "en". Si el archivo viejo no lo trae, sigue en español.
    std::string language = "es";
};

UserSettings loadUserSettings(const std::filesystem::path& file, float musicDefault, float effectDefault);
bool saveUserSettings(const UserSettings& settings, const std::filesystem::path& file);
void snapResolution(UserSettings& settings);
int resolutionIndex(const UserSettings& settings);
void stepResolution(UserSettings& settings, int delta);
const char* resolutionLabel(const UserSettings& settings);

// Lee cada .json del árbol. Si uno no parsea, error queda con la ruta y el motivo.
int auditJsonFiles(const std::filesystem::path& root, std::string& error);

}

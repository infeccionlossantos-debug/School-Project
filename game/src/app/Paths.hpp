#pragma once

#include <filesystem>

namespace gallimon {

// Carpeta data/ con los catálogos. Busca junto al directorio actual y junto al ejecutable,
// para que el programa arranque al hacer doble clic en build\gallimon.exe.
std::filesystem::path dataRoot();

// save/profile.json al lado de data/.
std::filesystem::path profilePath();

// Carpeta assets/ hermana de data/.
std::filesystem::path assetsRoot();

// Carpeta del juego: la que contiene data/ y assets/. No depende del directorio actual.
std::filesystem::path installRoot();

// Preferencias del jugador, junto a la instalación.
std::filesystem::path userSettingsPath();

}

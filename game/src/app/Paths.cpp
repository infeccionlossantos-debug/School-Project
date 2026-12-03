#include "app/Paths.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace gallimon {
namespace {

std::filesystem::path executableDir() {
    std::wstring buffer(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0 || length >= buffer.size()) return {};
    buffer.resize(length);
    return std::filesystem::path(buffer).parent_path();
}

bool hasAbilities(const std::filesystem::path& path) {
    std::error_code error;
    return std::filesystem::is_regular_file(path / "abilities" / "_index.json", error);
}

}  // namespace

std::filesystem::path dataRoot() {
    std::filesystem::path current;
    try {
        current = std::filesystem::current_path();
    } catch (const std::filesystem::filesystem_error&) {
        current.clear();
    }
    const std::filesystem::path exe = executableDir();
    const std::filesystem::path candidates[] = {
        current / "data",
        exe / "data",
        exe.parent_path() / "data",
        exe.parent_path().parent_path() / "game" / "data",
    };
    for (const std::filesystem::path& candidate : candidates) {
        if (hasAbilities(candidate)) return candidate;
    }
    return std::filesystem::path("data");
}

std::filesystem::path profilePath() {
    return dataRoot().parent_path() / "save" / "profile.json";
}

std::filesystem::path assetsRoot() {
    return dataRoot().parent_path() / "assets";
}

std::filesystem::path installRoot() {
    return dataRoot().parent_path();
}

std::filesystem::path userSettingsPath() {
    return installRoot() / "settings_user.json";
}

}  // namespace gallimon

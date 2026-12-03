#include "app/UserSettings.hpp"

#include "json/Json.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace gallimon {
namespace {

struct Resolution {
    int width;
    int height;
    const char* label;
};

const Resolution kResolutions[] = {
    {1280, 720, "1280 x 720"},
    {1600, 900, "1600 x 900"},
    {1920, 1080, "1920 x 1080"},
};

float clamp01(double value, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(static_cast<float>(value), 0.f, 1.f);
}

}  // namespace

void snapResolution(UserSettings& settings) {
    for (const Resolution& mode : kResolutions) {
        if (settings.width == mode.width && settings.height == mode.height) return;
    }
    settings.width = kResolutions[0].width;
    settings.height = kResolutions[0].height;
}

int resolutionIndex(const UserSettings& settings) {
    for (int i = 0; i < static_cast<int>(std::size(kResolutions)); ++i) {
        if (settings.width == kResolutions[i].width && settings.height == kResolutions[i].height) return i;
    }
    return 0;
}

void stepResolution(UserSettings& settings, int delta) {
    const int count = static_cast<int>(std::size(kResolutions));
    int index = resolutionIndex(settings) + delta;
    if (index < 0) index = count - 1;
    if (index >= count) index = 0;
    settings.width = kResolutions[index].width;
    settings.height = kResolutions[index].height;
}

const char* resolutionLabel(const UserSettings& settings) {
    return kResolutions[resolutionIndex(settings)].label;
}

UserSettings loadUserSettings(const std::filesystem::path& file, float musicDefault, float effectDefault) {
    UserSettings settings;
    settings.music = std::clamp(musicDefault, 0.f, 1.f);
    settings.effects = std::clamp(effectDefault, 0.f, 1.f);
    settings.master = 0.f;
    bool loaded = false;
    try {
        const Json json = Json::loadFile(file.string());
        if (!json.isObject()) throw std::runtime_error("el ajuste no es un objeto");
        settings.fullscreen = json.optionalBool("fullscreen").value_or(false);
        settings.width = static_cast<int>(json.numberOr("width", settings.width));
        settings.height = static_cast<int>(json.numberOr("height", settings.height));
        settings.master = clamp01(json.numberOr("master", 0), 0.f);
        settings.music = clamp01(json.numberOr("music", settings.music), settings.music);
        settings.effects = clamp01(json.numberOr("effects", settings.effects), settings.effects);
        const std::string code = json.textOr("language", "es");
        settings.language = code == "en" ? "en" : "es";
        loaded = true;
    } catch (const std::exception&) {
        loaded = false;
    }
    if (!loaded) {
        try {
            const Json legacy = Json::loadFile((file.parent_path() / "save" / "sound.json").string());
            if (const auto muted = legacy.optionalBool("muted")) settings.master = *muted ? 0.f : 1.f;
        } catch (const std::exception&) {
        }
    }
    snapResolution(settings);
    return settings;
}

bool saveUserSettings(const UserSettings& settings, const std::filesystem::path& file) {
    try {
        if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path());
        Json json = Json::makeObject();
        json["fullscreen"] = Json::makeBool(settings.fullscreen);
        json["width"] = Json::makeNumber(settings.width);
        json["height"] = Json::makeNumber(settings.height);
        json["master"] = Json::makeNumber(settings.master);
        json["music"] = Json::makeNumber(settings.music);
        json["effects"] = Json::makeNumber(settings.effects);
        json["language"] = Json::str(settings.language == "en" ? "en" : "es");
        const std::filesystem::path temp = file.string() + ".tmp";
        json.saveFile(temp.string());
        std::error_code copied;
        std::filesystem::copy_file(temp, file, std::filesystem::copy_options::overwrite_existing, copied);
        std::error_code removed;
        std::filesystem::remove(temp, removed);
        return !copied;
    } catch (const std::exception&) {
        return false;
    }
}

int auditJsonFiles(const std::filesystem::path& root, std::string& error) {
    error.clear();
    std::error_code failure;
    if (!std::filesystem::is_directory(root, failure)) {
        error = "No está la carpeta " + root.string();
        return 0;
    }
    int count = 0;
    std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, failure);
    const std::filesystem::recursive_directory_iterator end;
    for (; !failure && it != end; it.increment(failure)) {
        if (!it->is_regular_file(failure)) continue;
        if (it->path().extension() != ".json") continue;
        ++count;
        try {
            Json::loadFile(it->path().string());
        } catch (const std::exception& ex) {
            error = it->path().string() + ": " + ex.what();
            return count;
        }
    }
    if (failure) error = failure.message();
    return count;
}

}  // namespace gallimon

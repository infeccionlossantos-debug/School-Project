#include "app/WindowApp.hpp"

#include "app/BattleScreen.hpp"
#include "app/Paths.hpp"
#include "audio/Audio.hpp"
#include "data/Catalog.hpp"
#include "data/Demo.hpp"
#include "gfx/Presentation.hpp"
#include "gfx/Renderer.hpp"
#include "rng/Rng.hpp"
#include "app/UserSettings.hpp"
#include "save/Profile.hpp"
#include "save/Slots.hpp"
#include "sim/Formulas.hpp"
#include "text/Text.hpp"
#include "ui/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <psapi.h>
#include <timeapi.h>
#include <windows.h>

namespace gallimon {
namespace {

constexpr float kDesignW = 1280;
constexpr float kDesignH = 720;

enum class Mode { Menu, Play, Slots, Name, DeleteAsk, Leave, Board, Sheet, Dialogue, Battle, Level, Defeat, Complete, Settings };
enum class LeaveTo { Menu, Quit, NewGame, Load };

Color rgbColor(int r, int g, int b, float a = 1) {
    return Color{r / 255.f, g / 255.f, b / 255.f, a};
}

struct App {
    Renderer renderer;
    Presentation visuals;
    Audio audio;
    Catalog catalog;
    DemoRoster demo;
    Profile profile;
    std::string profileFile;
    std::filesystem::path slotsDir;
    std::vector<SaveGame> saves;
    std::string activeId;
    std::string slotName;
    std::string draftName;
    std::string pendingDelete;
    std::string note;
    double playSeconds = 0;
    bool dirty = false;
    bool paused = false;
    bool saveQueued = false;
    bool leaveAfter = false;
    bool returnToPause = false;
    bool settingsFromPause = false;
    LeaveTo leaveTo = LeaveTo::Menu;
    Mode resumeMode = Mode::Menu;
    bool resumePaused = false;
    PcgRng rng{1};
    std::unique_ptr<Battle> battle;
    BattleScreen screen;
    UiLayer menu;
    UiLayer pauseUi;
    Mode mode = Mode::Menu;
    int fightIndex = 0;
    int line = 0;
    std::string status;
    float pointerX = 0;
    float pointerY = 0;
    bool tracking = false;
    double fpsTime = 0;
    int frames = 0;
    float fade = 0;
    bool heardMode = false;
    Mode heard = Mode::Menu;
    bool inputLock = false;
    UserSettings settings;
    bool fullscreenOn = false;
    LONG windowedStyle = 0;
    RECT windowedPlace{0, 0, 0, 0};
    HWND hwnd = nullptr;

    void persist();
    void trySave(bool thenLeave);
    void requestLeave(LeaveTo to);
    void follow(LeaveTo to);
    void adopt(const SaveGame& game);
    void createNamed();
    void refreshSaves();
    void onEscape();
    void typeName(wchar_t ch);
    std::string trainerLabel(const Profile& card) const;
    bool playing() const;
    void setMode(Mode next);
    void rebuildMenu();
    void rebuildPause();
    void drawMenu(Renderer& gfx);
    void drawPause(Renderer& gfx);
    void clickMenu();
    void clickPause();
    void startCampaign();
    void openFight(int index);
    void beginBattle();
    void finishBattle();
    void leaveLevel(bool skip);
    bool canLevel() const;
    void paint();
    void tick(double dt);
    void applyAudio();
    void applyLanguage();
    void storeSettings();
    void nudgeVolume(float& channel, float delta);
    void applyChrome();
};

std::string percent(float value) {
    return std::to_string(static_cast<int>(std::lround(std::clamp(value, 0.f, 1.f) * 100.f))) + " %";
}

void retitle(std::string& text, const char* spanish, const char* english) {
    const std::string es = spanish ? spanish : "";
    const std::string en = english ? english : "";
    if (text == es || text == en) {
        text = tr(spanish, english);
        return;
    }
    if (!es.empty() && text.size() >= es.size() && text.compare(text.size() - es.size(), es.size(), es) == 0) {
        text.replace(text.size() - es.size(), es.size(), tr(spanish, english));
        return;
    }
    if (!en.empty() && text.size() >= en.size() && text.compare(text.size() - en.size(), en.size(), en) == 0) {
        text.replace(text.size() - en.size(), en.size(), tr(spanish, english));
    }
}

App* current = nullptr;

std::string App::trainerLabel(const Profile& card) const {
    if (demo.trainers.empty()) return tr("Ninguno", "None");
    if (card.campaign.complete) return demo.trainers.back().name;
    if (card.campaign.cleared <= 0) return tr("Ninguno", "None");
    const int index = card.campaign.cleared - 1;
    if (index >= 0 && index < static_cast<int>(demo.trainers.size())) return demo.trainers[static_cast<std::size_t>(index)].name;
    return tr("Ninguno", "None");
}

void App::applyLanguage() {
    setLanguage(settings.language == "en" ? Language::English : Language::Spanish);
    retitle(status, "Vence a los cinco en orden.", "Beat all five in order.");
    retitle(status, "Partida cargada.", "Game loaded.");
    retitle(status, " empieza la demostración.", " starts the demo.");
    retitle(note, "Se guardará al terminar la acción.", "It will save when the action finishes.");
    retitle(note, "Partida guardada.", "Game saved.");
    retitle(note, "No se pudo cargar la partida.", "The game could not be loaded.");
}

bool App::playing() const {
    return mode == Mode::Board || mode == Mode::Sheet || mode == Mode::Dialogue || mode == Mode::Battle || mode == Mode::Level || mode == Mode::Defeat || mode == Mode::Complete;
}

void App::persist() {
    if (activeId.empty()) return;
    SaveGame game;
    game.id = activeId;
    game.name = slotName.empty() ? tr("Partida", "Game") : slotName;
    game.playSeconds = playSeconds;
    game.trainer = trainerLabel(profile);
    game.profile = profile;
    game.fightIndex = fightIndex;
    game.timer = screen.selectionTimer();
    game.rng = rng.state();
    if (battle && battle->active() && !screen.showingResult() && !screen.busy()) {
        game.hasBattle = true;
        game.battle = battle->capture();
    }
    const std::string error = writeSave(slotsDir, game);
    if (!error.empty()) {
        note = error;
        return;
    }
    dirty = false;
}

void App::trySave(bool thenLeave) {
    const bool midAction = battle && screen.busy();
    if (midAction) {
        saveQueued = true;
        leaveAfter = thenLeave;
        returnToPause = !thenLeave;
        note = tr("Se guardará al terminar la acción.", "It will save when the action finishes.");
        if (mode == Mode::Leave) setMode(resumeMode);
        paused = false;
        return;
    }
    persist();
    note = dirty ? note : tr("Partida guardada.", "Game saved.");
    if (thenLeave && !dirty) follow(leaveTo);
}

void App::follow(LeaveTo to) {
    paused = false;
    settingsFromPause = false;
    saveQueued = false;
    leaveAfter = false;
    if (to == LeaveTo::Quit) {
        if (hwnd) DestroyWindow(hwnd);
        return;
    }
    if (to == LeaveTo::Menu) setMode(Mode::Menu);
    else if (to == LeaveTo::NewGame) {
        draftName.clear();
        setMode(Mode::Name);
    } else if (to == LeaveTo::Load) {
        refreshSaves();
        setMode(Mode::Slots);
    }
    rebuildMenu();
}

void App::requestLeave(LeaveTo to) {
    if (!dirty || activeId.empty()) {
        follow(to);
        return;
    }
    leaveTo = to;
    resumeMode = mode;
    resumePaused = paused;
    setMode(Mode::Leave);
}

void App::refreshSaves() {
    listSaves(slotsDir, saves, catalog);
}

void App::adopt(const SaveGame& game) {
    activeId = game.id;
    slotName = game.name;
    playSeconds = game.playSeconds;
    profile = game.profile;
    fightIndex = game.fightIndex;
    if (game.rng != 0) rng.setState(game.rng);
    battle.reset();
    paused = false;
    dirty = false;
    note.clear();
    if (game.hasBattle && fightIndex >= 0 && fightIndex < static_cast<int>(demo.trainers.size())) {
        const Trainer& trainer = demo.trainers[static_cast<std::size_t>(fightIndex)];
        Chicken enemy = trainer.chicken;
        enemy.currentHp = enemy.hp;
        battle = std::make_unique<Battle>(catalog, rng, profile.chicken, enemy, &trainer);
        battle->restore(game.battle);
        screen.start(catalog, *battle, profile, profile.chicken, enemy);
        screen.setSelectionTimer(game.timer);
        setMode(Mode::Battle);
        return;
    }
    setMode(profile.campaign.complete ? Mode::Complete : Mode::Board);
    status = tr("Partida cargada.", "Game loaded.");
}

void App::createNamed() {
    SaveGame game;
    unsigned long long tick = GetTickCount64();
    static int serial = 0;
    char ident[40];
    std::snprintf(ident, sizeof(ident), "%llx%d", tick, ++serial);
    game.id = ident;
    game.name = draftName.empty() ? tr("Partida", "Game") : draftName;
    activeId = game.id;
    slotName = game.name;
    playSeconds = 0;
    dirty = false;
    startCampaign();
}

void App::onEscape() {
    if (inputLock) return;
    if (mode == Mode::Settings) {
        if (settingsFromPause) {
            settingsFromPause = false;
            setMode(resumeMode);
            paused = true;
            rebuildPause();
        } else {
            setMode(Mode::Menu);
        }
        rebuildMenu();
        return;
    }
    if (mode == Mode::Leave || mode == Mode::DeleteAsk) {
        setMode(resumeMode);
        paused = resumePaused;
        if (paused) rebuildPause();
        rebuildMenu();
        return;
    }
    if (mode == Mode::Name || mode == Mode::Slots) {
        setMode(mode == Mode::Name ? Mode::Play : Mode::Play);
        rebuildMenu();
        return;
    }
    if (mode == Mode::Play) {
        setMode(Mode::Menu);
        rebuildMenu();
        return;
    }
    if (!playing()) return;
    paused = !paused;
    if (paused) rebuildPause();
}

void App::typeName(wchar_t ch) {
    if (ch == L'\b') {
        while (!draftName.empty() && (static_cast<unsigned char>(draftName.back()) & 0xC0) == 0x80) draftName.pop_back();
        if (!draftName.empty()) draftName.pop_back();
        return;
    }
    if (ch < 32) return;
    int count = 0;
    for (unsigned char byte : draftName) {
        if ((byte & 0xC0) != 0x80) ++count;
    }
    if (count >= 24) return;
    char utf8[8];
    const int written = WideCharToMultiByte(CP_UTF8, 0, &ch, 1, utf8, 8, nullptr, nullptr);
    if (written > 0) draftName.append(utf8, static_cast<std::size_t>(written));
}

void App::setMode(Mode next) {
    if (mode == next) return;
    mode = next;
    inputLock = true;
}

void App::applyAudio() {
    const float master = std::clamp(settings.master, 0.f, 1.f);
    audio.setMusicVolume(master * std::clamp(settings.music, 0.f, 1.f));
    audio.setEffectVolume(master * std::clamp(settings.effects, 0.f, 1.f));
}

void App::storeSettings() {
    saveUserSettings(settings, userSettingsPath());
}

void App::nudgeVolume(float& channel, float delta) {
    channel = std::clamp(channel + delta, 0.f, 1.f);
    storeSettings();
    applyAudio();
    rebuildMenu();
}

void App::applyChrome() {
    if (!hwnd) return;
    if (settings.fullscreen) {
        if (!fullscreenOn) {
            windowedStyle = GetWindowLongW(hwnd, GWL_STYLE);
            GetWindowRect(hwnd, &windowedPlace);
            fullscreenOn = true;
        }
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        const HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        if (!GetMonitorInfoW(monitor, &info)) return;
        SetWindowLongW(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(hwnd, HWND_TOP, info.rcMonitor.left, info.rcMonitor.top, info.rcMonitor.right - info.rcMonitor.left,
                     info.rcMonitor.bottom - info.rcMonitor.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        return;
    }
    RECT now{};
    GetWindowRect(hwnd, &now);
    if (!fullscreenOn) windowedPlace = now;
    SetWindowLongW(hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
    fullscreenOn = false;
    RECT bounds{0, 0, settings.width, settings.height};
    AdjustWindowRect(&bounds, WS_OVERLAPPEDWINDOW, FALSE);
    const int x = windowedPlace.left == 0 && windowedPlace.top == 0 ? now.left : windowedPlace.left;
    const int y = windowedPlace.left == 0 && windowedPlace.top == 0 ? now.top : windowedPlace.top;
    SetWindowPos(hwnd, nullptr, x, y, bounds.right - bounds.left, bounds.bottom - bounds.top, SWP_NOZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

bool App::canLevel() const {
    if (!profile.hasChicken) return false;
    if (profile.chicken.level >= catalog.settings().maxLevel) return false;
    return profile.chicken.xp >= xpNeeded(catalog.settings(), profile.chicken.level);
}

void App::rebuildMenu() {
    menu.clear();
    auto add = [&](const std::string& id, const std::string& label, const std::string& detail, UiRect rect, int style, bool enabled = true) {
        UiButton button;
        button.id = id;
        button.label = label;
        button.detail = detail;
        button.rect = rect;
        button.style = style;
        button.enabled = enabled;
        menu.add(button);
    };
    if (mode == Mode::Menu) {
        add("play", tr("Jugar", "Play"), "", {440, 280, 400, 56}, 0);
        add("settings", tr("Ajustes", "Settings"), "", {440, 356, 400, 56}, 5);
        add("exit", tr("Salir", "Quit"), "", {440, 432, 400, 56}, 2);
    } else if (mode == Mode::Play) {
        add("load", tr("Cargar partida", "Load game"), "", {440, 280, 400, 56}, 0);
        add("new", tr("Nueva partida", "New game"), "", {440, 356, 400, 56}, 5);
        add("back", tr("Volver", "Back"), "", {440, 432, 400, 56}, 2);
    } else if (mode == Mode::Slots) {
        float y = 150;
        const int shown = std::min(static_cast<int>(saves.size()), 6);
        for (int i = 0; i < shown; ++i) {
            const SaveGame& game = saves[static_cast<std::size_t>(i)];
            add("load:" + game.id, tr("Cargar", "Load"), "", {860, y, 150, 48}, 0);
            add("drop:" + game.id, tr("Eliminar", "Delete"), "", {1024, y, 170, 48}, 2);
            y += 78;
        }
        add("back", tr("Volver", "Back"), "", {440, 640, 400, 48}, 5);
    } else if (mode == Mode::Name) {
        add("start", tr("Empezar", "Start"), "", {440, 430, 400, 56}, 0);
        add("back", tr("Volver", "Back"), "", {440, 506, 400, 48}, 5);
    } else if (mode == Mode::DeleteAsk) {
        add("yes", tr("Eliminar", "Delete"), "", {440, 380, 400, 56}, 2);
        add("no", tr("Cancelar", "Cancel"), "", {440, 452, 400, 56}, 5);
    } else if (mode == Mode::Leave) {
        add("save-leave", tr("Guardar y salir", "Save and leave"), "", {440, 340, 400, 52}, 0);
        add("discard", tr("Salir sin guardar", "Leave without saving"), "", {440, 408, 400, 52}, 2);
        add("no", tr("Cancelar", "Cancel"), "", {440, 476, 400, 52}, 5);
    } else if (mode == Mode::Settings) {
        add("lang-prev", "<", "", {360, 96, 72, 40}, 5);
        add("lang-next", ">", "", {848, 96, 72, 40}, 5);
        add("screen", settings.fullscreen ? tr("Pantalla: completa", "Screen: fullscreen") : tr("Pantalla: ventana", "Screen: windowed"), "", {440, 148, 400, 44}, 0);
        add("res-prev", "<", "", {360, 214, 72, 40}, 5);
        add("res-next", ">", "", {848, 214, 72, 40}, 5);
        add("master-down", "-", "", {360, 276, 72, 40}, 5);
        add("master-up", "+", "", {848, 276, 72, 40}, 5);
        add("music-down", "-", "", {360, 338, 72, 40}, 5);
        add("music-up", "+", "", {848, 338, 72, 40}, 5);
        add("effects-down", "-", "", {360, 400, 72, 40}, 5);
        add("effects-up", "+", "", {848, 400, 72, 40}, 5);
        add("home", tr("Volver", "Back"), "", {440, 500, 400, 48}, 2);
    } else if (mode == Mode::Board) {
        float y = 168;
        const int count = static_cast<int>(demo.trainers.size());
        for (int i = 0; i < count; ++i) {
            const Trainer& trainer = demo.trainers[static_cast<std::size_t>(i)];
            const TrainerGate gate = trainerGate(profile.campaign, i, count);
            std::string detail = std::string(tr("Nv. ", "Lv. ")) + std::to_string(trainer.chicken.level) + "  " + catalog.typeLabel(trainer.chicken.tipo);
            bool enabled = false;
            if (gate == TrainerGate::Beaten) detail = tr("Vencido", "Defeated");
            else if (gate == TrainerGate::Locked) detail = tr("Bloqueado", "Locked");
            else enabled = true;
            add("fight:" + std::to_string(i), trainer.name, detail, {260, y, 760, 64}, enabled ? 0 : 5, enabled);
            y += 78;
        }
        add("sheet", tr("Ficha", "Sheet"), "", {80, 640, 220, 48}, 5);
        add("home", tr("Menú", "Menu"), "", {980, 640, 220, 48}, 2);
    } else if (mode == Mode::Sheet) {
        add("back", tr("Volver", "Back"), "", {490, 640, 300, 48}, 5);
    } else if (mode == Mode::Dialogue) {
        const Trainer& trainer = demo.trainers[static_cast<std::size_t>(fightIndex)];
        const bool last = line + 1 >= static_cast<int>(trainer.dialogue.size());
        add("next", last ? tr("A luchar", "Fight") : tr("Siguiente", "Next"), "", {440, 560, 400, 56}, last ? 0 : 5);
        add("back", tr("Volver", "Back"), "", {440, 630, 400, 44}, 2);
    } else if (mode == Mode::Level) {
        const Settings& rules = catalog.settings();
        add("stat:hp", tr("Vida", "Health"), "+" + std::to_string(boostFor(rules, "hp")), {340, 300, 280, 64}, 0);
        add("stat:atk", tr("Ataque", "Attack"), "+" + std::to_string(boostFor(rules, "atk")), {660, 300, 280, 64}, 0);
        add("stat:def", tr("Defensa", "Defense"), "+" + std::to_string(boostFor(rules, "def")), {340, 380, 280, 64}, 0);
        add("stat:spd", tr("Velocidad", "Speed"), "+" + std::to_string(boostFor(rules, "spd")), {660, 380, 280, 64}, 0);
        add("later", tr("Más tarde", "Later"), "", {440, 480, 400, 48}, 5);
    } else if (mode == Mode::Defeat) {
        add("retry", tr("Reintentar", "Retry"), "", {440, 400, 400, 56}, 0);
        add("back", tr("Volver", "Back"), "", {440, 472, 400, 48}, 5);
    } else if (mode == Mode::Complete) {
        add("sheet", tr("Ver ficha", "View sheet"), "", {440, 430, 400, 52}, 0);
        add("home", tr("Menú", "Menu"), "", {440, 500, 400, 48}, 5);
    }
    if (tracking) menu.pointer(pointerX, pointerY);
}

void App::rebuildPause() {
    pauseUi.clear();
    auto add = [&](const std::string& id, const std::string& label, float y, int style) {
        UiButton button;
        button.id = id;
        button.label = label;
        button.rect = {440, y, 400, 52};
        button.style = style;
        pauseUi.add(button);
    };
    add("continue", tr("Continuar", "Continue"), 230, 0);
    add("save", tr("Guardar partida", "Save game"), 294, 5);
    add("settings", tr("Ajustes", "Settings"), 358, 5);
    add("menu", tr("Volver al menú principal", "Return to main menu"), 422, 5);
    add("quit", tr("Salir del juego", "Quit game"), 486, 2);
    if (tracking) pauseUi.pointer(pointerX, pointerY);
}

void App::startCampaign() {
    battle.reset();
    profile.chicken = demo.player;
    prepareDemoBattle(profile.chicken);
    profile.chicken.wins = 0;
    profile.chicken.losses = 0;
    profile.items = demo.items;
    profile.hasChicken = true;
    profile.campaign = {};
    profile.campaign.active = true;
    persist();
    setMode(Mode::Board);
    status = profile.chicken.name + std::string(tr(" empieza la demostración.", " starts the demo."));
    rebuildMenu();
}

void App::openFight(int index) {
    if (trainerGate(profile.campaign, index, static_cast<int>(demo.trainers.size())) != TrainerGate::Open) return;
    fightIndex = index;
    line = 0;
    dirty = true;
    setMode(Mode::Dialogue);
    rebuildMenu();
}

void App::beginBattle() {
    if (fightIndex < 0 || fightIndex >= static_cast<int>(demo.trainers.size())) return;
    prepareDemoBattle(profile.chicken);
    const Trainer& trainer = demo.trainers[static_cast<std::size_t>(fightIndex)];
    Chicken enemy = trainer.chicken;
    enemy.currentHp = enemy.hp;
    battle = std::make_unique<Battle>(catalog, rng, profile.chicken, enemy, &trainer);
    screen.start(catalog, *battle, profile, profile.chicken, enemy);
    dirty = true;
    setMode(Mode::Battle);
}

void App::leaveLevel(bool skip) {
    persist();
    if (!skip && canLevel()) {
        setMode(Mode::Level);
        rebuildMenu();
        return;
    }
    setMode(profile.campaign.complete ? Mode::Complete : Mode::Board);
    rebuildMenu();
}

void App::finishBattle() {
    if (!battle) return;
    const int winner = battle->winner();
    battle.reset();
    prepareDemoBattle(profile.chicken);
    if (winner == 0) {
        const int beaten = fightIndex + 1;
        if (profile.campaign.cleared < beaten) profile.campaign.cleared = beaten;
        if (profile.campaign.cleared >= static_cast<int>(demo.trainers.size())) profile.campaign.complete = true;
        leaveLevel(false);
        return;
    }
    persist();
    setMode(Mode::Defeat);
    rebuildMenu();
}

void App::clickPause() {
    if (inputLock) return;
    const std::string id = pauseUi.click(pointerX, pointerY);
    if (id.empty()) return;
    audio.playEffect(visuals.sound("select"));
    if (id == "continue") paused = false;
    else if (id == "save") trySave(false);
    else if (id == "settings") {
        settingsFromPause = true;
        resumeMode = mode;
        resumePaused = true;
        paused = false;
        setMode(Mode::Settings);
    } else if (id == "menu") requestLeave(LeaveTo::Menu);
    else if (id == "quit") requestLeave(LeaveTo::Quit);
    rebuildMenu();
}

void App::clickMenu() {
    if (inputLock) return;
    const std::string id = menu.click(pointerX, pointerY);
    if (id.empty()) return;
    audio.playEffect(visuals.sound("select"));
    if (id == "exit" && hwnd) {
        DestroyWindow(hwnd);
        return;
    }
    if (id == "play") setMode(Mode::Play);
    else if (id == "load") requestLeave(LeaveTo::Load);
    else if (id == "new") requestLeave(LeaveTo::NewGame);
    else if (id == "start") {
        createNamed();
        return;
    } else if (id == "save-leave") {
        trySave(true);
        return;
    } else if (id == "discard") {
        dirty = false;
        follow(leaveTo);
        return;
    } else if (id == "settings") {
        settingsFromPause = false;
        setMode(Mode::Settings);
    } else if (id == "screen") {
        settings.fullscreen = !settings.fullscreen;
        storeSettings();
        applyChrome();
    } else if (id == "lang-prev" || id == "lang-next") {
        settings.language = settings.language == "en" ? "es" : "en";
        applyLanguage();
        storeSettings();
    } else if (id == "res-prev" || id == "res-next") {
        stepResolution(settings, id == "res-next" ? 1 : -1);
        storeSettings();
        if (!settings.fullscreen) applyChrome();
    } else if (id == "master-down") {
        nudgeVolume(settings.master, -0.1f);
        return;
    } else if (id == "master-up") {
        nudgeVolume(settings.master, 0.1f);
        return;
    } else if (id == "music-down") {
        nudgeVolume(settings.music, -0.1f);
        return;
    } else if (id == "music-up") {
        nudgeVolume(settings.music, 0.1f);
        return;
    } else if (id == "effects-down") {
        nudgeVolume(settings.effects, -0.1f);
        return;
    } else if (id == "effects-up") {
        nudgeVolume(settings.effects, 0.1f);
        return;
    } else if (id == "yes") {
        const std::string doomed = pendingDelete;
        removeSave(slotsDir, doomed);
        if (doomed == activeId) {
            activeId.clear();
            slotName.clear();
            dirty = false;
            battle.reset();
            profile = {};
        }
        pendingDelete.clear();
        refreshSaves();
        setMode(Mode::Slots);
    } else if (id == "no") {
        setMode(mode == Mode::Leave ? resumeMode : Mode::Slots);
        if (mode != Mode::Slots) paused = resumePaused;
    } else if (id == "home") {
        if (mode == Mode::Settings && settingsFromPause) {
            settingsFromPause = false;
            setMode(resumeMode);
            paused = true;
            rebuildPause();
        } else if (mode == Mode::Settings) setMode(Mode::Menu);
        else requestLeave(LeaveTo::Menu);
    } else if (id == "sheet") {
        setMode(Mode::Sheet);
    } else if (id == "back") {
        if (mode == Mode::Play || mode == Mode::Name) setMode(Mode::Play == mode ? Mode::Menu : Mode::Play);
        else if (mode == Mode::Slots) setMode(Mode::Play);
        else setMode((mode == Mode::Sheet && profile.campaign.complete) ? Mode::Complete : Mode::Board);
    } else if (id.rfind("load:", 0) == 0) {
        SaveGame game;
        const std::string error = readSave(slotsDir, id.substr(5), game, catalog);
        if (!error.empty()) note = tr("No se pudo cargar la partida.", "The game could not be loaded.");
        else {
            adopt(game);
            return;
        }
    } else if (id.rfind("drop:", 0) == 0) {
        pendingDelete = id.substr(5);
        resumeMode = mode;
        resumePaused = false;
        setMode(Mode::DeleteAsk);
    } else if (id.rfind("fight:", 0) == 0) {
        openFight(std::stoi(id.substr(6)));
        return;
    } else if (id == "next") {
        const Trainer& trainer = demo.trainers[static_cast<std::size_t>(fightIndex)];
        if (line + 1 < static_cast<int>(trainer.dialogue.size())) ++line;
        else {
            beginBattle();
            return;
        }
    } else if (id == "retry") {
        beginBattle();
        return;
    } else if (id.rfind("stat:", 0) == 0) {
        if (tryLevelUp(profile.chicken, catalog.settings(), id.substr(5))) leaveLevel(false);
        return;
    } else if (id == "later") {
        leaveLevel(true);
        return;
    }
    rebuildMenu();
}

void App::drawMenu(Renderer& gfx) {
    gfx.fillGradient(0, 0, kDesignW, kDesignH, rgbColor(18, 10, 10), rgbColor(42, 16, 16));
    if (mode == Mode::Menu || mode == Mode::Play) {
        gfx.drawText("GALLIMON", 0, 48, kDesignW, 70, rgbColor(255, 70, 70), 54, true, true);
        gfx.drawText(mode == Mode::Play ? tr("Jugar", "Play") : tr("Campaña de demostración", "Demo campaign"), 0, 124, kDesignW, 28, rgbColor(220, 200, 180), 18, true, false);
    } else if (mode == Mode::Slots) {
        gfx.drawText(tr("Partidas", "Games"), 0, 36, kDesignW, 48, rgbColor(255, 70, 70), 36, true, true);
        if (saves.empty()) gfx.drawText(tr("No hay partidas guardadas.", "There are no saved games."), 0, 220, kDesignW, 32, rgbColor(220, 200, 180), 18, true, false);
        float y = 150;
        const int shown = std::min(static_cast<int>(saves.size()), 6);
        for (int i = 0; i < shown; ++i) {
            const SaveGame& game = saves[static_cast<std::size_t>(i)];
            const int level = game.profile.hasChicken ? game.profile.chicken.level : 1;
            std::string trainer = game.trainer;
            if (trainer == "Ninguno" || trainer == "None") trainer = tr("Ninguno", "None");
            else if (trainer == "Sin empezar" || trainer == "Not started") trainer = tr("Sin empezar", "Not started");
            else if (trainer.rfind("Avance ", 0) == 0) trainer = std::string(tr("Avance ", "Progress ")) + trainer.substr(7);
            else if (trainer.rfind("Progress ", 0) == 0) trainer = std::string(tr("Avance ", "Progress ")) + trainer.substr(9);
            const std::string summary = game.name + "    " + std::string(tr("Nv. ", "Lv. ")) + std::to_string(level) + "    " + trainer;
            gfx.drawText(summary, 70, y, 770, 24, rgbColor(255, 236, 214), 16, false, true);
            gfx.drawText(formatPlayTime(game.playSeconds) + "    " + game.updated, 70, y + 24, 770, 22, rgbColor(180, 180, 180), 14, false, false);
            y += 78;
        }
    } else if (mode == Mode::Name) {
        gfx.drawText(tr("Nueva partida", "New game"), 0, 80, kDesignW, 48, rgbColor(255, 70, 70), 36, true, true);
        gfx.drawText(tr("Nombre de la partida", "Game name"), 0, 180, kDesignW, 28, rgbColor(220, 200, 180), 16, true, false);
        gfx.fillRect(340, 240, 600, 64, rgbColor(10, 10, 10, 0.92f), 8);
        gfx.strokeRect(340, 240, 600, 64, rgbColor(139, 0, 0), 2, 8);
        gfx.drawText(draftName.empty() ? tr("Partida", "Game") : draftName, 360, 252, 560, 40, rgbColor(255, 255, 255), 22, true, true);
    } else if (mode == Mode::DeleteAsk) {
        std::string label = tr("esta partida", "this game");
        for (const SaveGame& game : saves) {
            if (game.id == pendingDelete) label = game.name;
        }
        gfx.drawText(std::string(tr("¿Eliminar ", "Delete ")) + label + "?", 160, 220, 960, 80, rgbColor(255, 220, 200), 24, true, false, true);
        gfx.drawText(tr("Las demás partidas no cambian.", "The other games stay as they are."), 0, 310, kDesignW, 28, rgbColor(180, 180, 180), 16, true, false);
    } else if (mode == Mode::Leave) {
        gfx.drawText(tr("Hay cambios sin guardar.", "There are unsaved changes."), 160, 200, 960, 60, rgbColor(255, 220, 200), 24, true, false);
    } else if (mode == Mode::Settings) {
        gfx.drawText(tr("Ajustes", "Settings"), 0, 24, kDesignW, 44, rgbColor(255, 70, 70), 32, true, true);
        gfx.drawText(tr("Idioma", "Language"), 440, 74, 400, 20, rgbColor(220, 200, 180), 15, true, false);
        gfx.drawText(settings.language == "en" ? "English" : "Español", 440, 96, 400, 40, rgbColor(255, 255, 255), 20, true, true);
        gfx.drawText(tr("Resolución", "Resolution"), 440, 192, 400, 20, rgbColor(220, 200, 180), 15, true, false);
        gfx.drawText(resolutionLabel(settings), 440, 214, 400, 40, rgbColor(255, 255, 255), 20, true, true);
        gfx.drawText(tr("Volumen general", "Master volume"), 440, 254, 400, 20, rgbColor(220, 200, 180), 15, true, false);
        gfx.drawText(percent(settings.master), 440, 276, 400, 40, rgbColor(255, 255, 255), 20, true, true);
        gfx.drawText(tr("Música", "Music"), 440, 316, 400, 20, rgbColor(220, 200, 180), 15, true, false);
        gfx.drawText(percent(settings.music), 440, 338, 400, 40, rgbColor(255, 255, 255), 20, true, true);
        gfx.drawText(tr("Efectos", "Effects"), 440, 378, 400, 20, rgbColor(220, 200, 180), 15, true, false);
        gfx.drawText(percent(settings.effects), 440, 400, 400, 40, rgbColor(255, 255, 255), 20, true, true);
        gfx.drawText(tr("Con el general en 0 % el juego permanece en silencio.", "At 0% master volume the game stays silent."), 160, 452, 960, 24, rgbColor(170, 170, 170), 15, true, false);
    }
    if (mode == Mode::Board && profile.hasChicken) {
        gfx.drawText(tr("Entrenadores", "Trainers"), 0, 36, kDesignW, 40, rgbColor(255, 70, 70), 32, true, true);
        const std::string progress = slotName + "    " + profile.chicken.name + "   " + std::string(tr("Nv. ", "Lv. ")) + std::to_string(profile.chicken.level) + "   " +
                                      std::to_string(profile.campaign.cleared) + "/" + std::to_string(demo.trainers.size()) +
                                      "   XP " + std::to_string(profile.chicken.xp) + "/" +
                                      std::to_string(xpNeeded(catalog.settings(), profile.chicken.level));
        gfx.drawText(progress, 160, 90, 960, 28, rgbColor(220, 200, 180), 16, true, false);
        gfx.drawText(status, 160, 122, 960, 24, rgbColor(180, 180, 180), 14, true, false);
    } else if (mode == Mode::Sheet && profile.hasChicken) {
        const Chicken& chicken = profile.chicken;
        gfx.drawText(chicken.name, 0, 40, kDesignW, 48, rgbColor(255, 255, 255), 32, true, true);
        gfx.drawText(std::string(tr("Nv. ", "Lv. ")) + std::to_string(chicken.level) + "   " + catalog.typeLabel(chicken.tipo), 0, 96, kDesignW, 28, rgbColor(200, 200, 200), 18, true, false);
        const std::string stats = "HP " + std::to_string(static_cast<int>(chicken.currentHp)) + "/" + std::to_string(static_cast<int>(chicken.hp)) +
                                   "    ATK " + std::to_string(static_cast<int>(chicken.atk)) + "    DEF " +
                                   std::to_string(static_cast<int>(chicken.def)) + "    SPD " + std::to_string(static_cast<int>(chicken.spd));
        gfx.drawText(stats, 0, 150, kDesignW, 32, rgbColor(255, 221, 176), 20, true, true);
        gfx.drawText("XP " + std::to_string(chicken.xp) + "/" + std::to_string(xpNeeded(catalog.settings(), chicken.level)) +
                         std::string(tr("    Victorias ", "    Wins ")) + std::to_string(chicken.wins) + std::string(tr("    Derrotas ", "    Losses ")) + std::to_string(chicken.losses),
                     0, 190, kDesignW, 28, rgbColor(180, 180, 180), 16, true, false);
        float y = 250;
        gfx.drawText(tr("Habilidades", "Abilities"), 180, y, 400, 24, rgbColor(255, 80, 80), 16, false, true);
        y += 32;
        for (const std::string& id : chicken.abilities) {
            const Ability* ability = catalog.findAbility(id);
            gfx.drawText(ability ? shown("abilities", ability->id, "label", ability->label) + "  —  " + shown("abilities", ability->id, "desc", ability->desc) : id, 180, y, 700, 26, rgbColor(255, 255, 255), 16, false, false);
            y += 30;
        }
        y += 16;
        gfx.drawText(tr("Inventario", "Inventory"), 180, y, 400, 24, rgbColor(255, 80, 80), 16, false, true);
        y += 32;
        for (const BattleItem& item : catalog.settings().battleItems) {
            const int qty = profile.items.count(item.item) ? profile.items.at(item.item) : 0;
            gfx.drawText(shown("items", item.item, "label", item.label) + "   x" + std::to_string(qty), 180, y, 700, 26, rgbColor(220, 220, 220), 16, false, false);
            y += 28;
        }
    } else if (mode == Mode::Dialogue) {
        const Trainer& trainer = demo.trainers[static_cast<std::size_t>(fightIndex)];
        gfx.drawText(trainer.name, 0, 80, kDesignW, 40, rgbColor(255, 70, 70), 28, true, true);
        gfx.drawText(trainer.chicken.name + "   " + std::string(tr("Nv. ", "Lv. ")) + std::to_string(trainer.chicken.level) + "   " + catalog.typeLabel(trainer.chicken.tipo),
                     0, 128, kDesignW, 28, rgbColor(200, 200, 200), 16, true, false);
        gfx.fillRect(240, 220, 800, 220, rgbColor(10, 10, 10, 0.92f), 12);
        gfx.strokeRect(240, 220, 800, 220, rgbColor(139, 0, 0), 2, 12);
        if (line >= 0 && line < static_cast<int>(trainer.dialogue.size())) {
            gfx.drawText(shownLine(trainer.id, line, trainer.dialogue[static_cast<std::size_t>(line)].npcText), 270, 250, 740, 160, rgbColor(255, 236, 214), 22, true, false, true);
        }
    } else if (mode == Mode::Level) {
        gfx.drawText(tr("Subir de nivel", "Level up"), 0, 80, kDesignW, 48, rgbColor(255, 70, 70), 36, true, true);
        gfx.drawText(tr("Elige una sola estadística. El resto no cambia.", "Choose a single stat. The rest stay the same."), 0, 150, kDesignW, 30, rgbColor(220, 200, 180), 18, true, false);
        gfx.drawText(profile.chicken.name + "   " + std::string(tr("Nv. ", "Lv. ")) + std::to_string(profile.chicken.level) + "   XP " + std::to_string(profile.chicken.xp),
                     0, 200, kDesignW, 28, rgbColor(200, 200, 200), 16, true, false);
    } else if (mode == Mode::Defeat) {
        const Trainer& trainer = demo.trainers[static_cast<std::size_t>(fightIndex)];
        gfx.drawText(tr("Has perdido", "You lost"), 0, 160, kDesignW, 56, rgbColor(255, 70, 70), 42, true, true);
        gfx.drawText(trainer.name + std::string(tr(" sigue en el camino. Puedes reintentar con la vida llena.", " is still on the road. You can retry at full health.")), 180, 250, 920, 70, rgbColor(230, 210, 190), 18, true, false, true);
    } else if (mode == Mode::Complete) {
        gfx.drawText(tr("Demo completada", "Demo complete"), 0, 140, kDesignW, 64, rgbColor(255, 70, 70), 46, true, true);
        gfx.drawText(profile.chicken.name + std::string(tr(" venció a los cinco entrenadores.", " defeated the five trainers.")), 0, 230, kDesignW, 32, rgbColor(255, 230, 200), 20, true, false);
        gfx.drawText(std::string(tr("Nv. ", "Lv. ")) + std::to_string(profile.chicken.level) + std::string(tr("    Victorias ", "    Wins ")) + std::to_string(profile.chicken.wins) + std::string(tr("    Derrotas ", "    Losses ")) +
                         std::to_string(profile.chicken.losses),
                     0, 280, kDesignW, 28, rgbColor(200, 200, 200), 16, true, false);
    }
    menu.draw(gfx);
}

void App::drawPause(Renderer& gfx) {
    gfx.fillRect(0, 0, kDesignW, kDesignH, rgbColor(0, 0, 0, 0.62f));
    gfx.fillRect(360, 150, 560, 460, rgbColor(18, 10, 10, 0.96f), 12);
    gfx.strokeRect(360, 150, 560, 460, rgbColor(139, 0, 0), 2, 12);
    gfx.drawText(tr("Pausa", "Pause"), 360, 168, 560, 40, rgbColor(255, 70, 70), 28, true, true);
    if (!note.empty()) gfx.drawText(note, 390, 560, 500, 24, rgbColor(220, 200, 180), 14, true, false);
    pauseUi.draw(gfx);
}

void App::paint() {
    if (!renderer.begin()) return;
    RECT rect{};
    GetClientRect(hwnd, &rect);
    float scale = 1, ox = 0, oy = 0;
    fitView(static_cast<float>(rect.right), static_cast<float>(rect.bottom), kDesignW, kDesignH, scale, ox, oy);
    renderer.resetView();
    renderer.clear(Color{0, 0, 0, 1});
    renderer.setView(scale, ox, oy);
    if (mode == Mode::Battle) screen.draw(renderer);
    else drawMenu(renderer);
    if (paused && playing()) drawPause(renderer);
    if (fade > 0) renderer.fillRect(0, 0, kDesignW, kDesignH, rgbColor(0, 0, 0, std::min(1.f, fade)));
    renderer.end();
}

void App::tick(double dt) {
    if (!heardMode || mode != heard) {
        const bool changed = heardMode;
        heardMode = true;
        heard = mode;
        if (changed) fade = 1;
        const std::string track = visuals.sound(mode == Mode::Battle ? "battle" : "menu");
        if (!track.empty()) audio.playMusic(track);
    }
    if (fade > 0) fade = std::max(0.f, fade - static_cast<float>(dt / visuals.transitionSeconds()));
    if (fade <= 0.f) inputLock = false;
    if (playing() && !paused && fade <= 0.f) playSeconds += dt;
    if (mode == Mode::Battle) {
        screen.setPaused(paused || fade > 0.f);
        screen.setTimerHold(fade > 0.f || paused);
        if (!paused && fade <= 0.f) screen.update(dt);
        if (saveQueued && !paused && !screen.busy()) {
            saveQueued = false;
            persist();
            note = dirty ? note : tr("Partida guardada.", "Game saved.");
            if (leaveAfter && !dirty) {
                leaveAfter = false;
                returnToPause = false;
                follow(leaveTo);
            } else if (returnToPause && !dirty) {
                returnToPause = false;
                paused = true;
                rebuildPause();
            }
        }
    }
    fpsTime += dt;
    ++frames;
    if (fpsTime >= 2.0) {
        std::printf("Ventana: %.1f fps, %.2f ms\n", frames / fpsTime, fpsTime / frames * 1000.0);
        fpsTime = 0;
        frames = 0;
    }
}

LRESULT CALLBACK onMessage(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        auto* created = reinterpret_cast<LPCREATESTRUCT>(lparam);
        current = static_cast<App*>(created->lpCreateParams);
        return DefWindowProcW(window, message, wparam, lparam);
    }
    App* app = current;
    if (!app) return DefWindowProcW(window, message, wparam, lparam);
    switch (message) {
    case WM_SIZE:
        app->renderer.resize(LOWORD(lparam), HIWORD(lparam));
        return 0;
    case WM_MOUSEMOVE:
    case WM_LBUTTONUP: {
        RECT rect{};
        GetClientRect(window, &rect);
        float scale = 1, ox = 0, oy = 0;
        fitView(static_cast<float>(rect.right), static_cast<float>(rect.bottom), kDesignW, kDesignH, scale, ox, oy);
        const float mx = static_cast<float>(static_cast<short>(LOWORD(lparam)));
        const float my = static_cast<float>(static_cast<short>(HIWORD(lparam)));
        app->pointerX = scale > 0 ? (mx - ox) / scale : 0;
        app->pointerY = scale > 0 ? (my - oy) / scale : 0;
        app->tracking = true;
        if (message == WM_LBUTTONUP && app->inputLock) return 0;
        if (app->paused && app->playing()) {
            app->pauseUi.pointer(app->pointerX, app->pointerY);
            if (message == WM_LBUTTONUP) app->clickPause();
        } else if (app->mode == Mode::Battle) {
            app->screen.pointer(app->pointerX, app->pointerY);
            if (message == WM_LBUTTONUP) {
                if (app->screen.click(app->pointerX, app->pointerY) == "continue") app->finishBattle();
                else if (!app->screen.showingResult()) app->dirty = true;
            }
        } else {
            app->menu.pointer(app->pointerX, app->pointerY);
            if (message == WM_LBUTTONUP) app->clickMenu();
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wparam == VK_ESCAPE) {
            app->onEscape();
            return 0;
        }
        if (wparam == VK_BACK && app->mode == Mode::Name && !app->inputLock) {
            app->typeName(L'\b');
            return 0;
        }
        return DefWindowProcW(window, message, wparam, lparam);
    case WM_CHAR:
        if (app->mode == Mode::Name && !app->inputLock && wparam >= 32 && wparam != 127) {
            app->typeName(static_cast<wchar_t>(wparam));
        }
        return 0;
    case WM_CLOSE:
        if (app->mode != Mode::Leave && app->dirty && !app->activeId.empty()) {
            app->requestLeave(LeaveTo::Quit);
            return 0;
        }
        DestroyWindow(window);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        BeginPaint(window, &paint);
        app->paint();
        EndPaint(window, &paint);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        app->renderer.shutdown();
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}

}  // namespace

int runWindow(int argc, char** argv) {
    std::uint64_t seed = 1;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--seed" && i + 1 < argc) seed = static_cast<std::uint64_t>(std::stoull(argv[++i]));
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    App app;
    app.rng = PcgRng(seed);
    const std::filesystem::path data = dataRoot();
    app.profileFile = profilePath().string();
    const std::string error = app.catalog.load(data.string());
    if (!error.empty()) {
        MessageBoxA(nullptr, error.c_str(), "Gallimon", MB_ICONERROR);
        CoUninitialize();
        return 1;
    }
    const std::string demoError = loadDemo(app.demo, (data / "demo.json").string(), app.catalog);
    if (!demoError.empty()) {
        MessageBoxA(nullptr, demoError.c_str(), "Gallimon", MB_ICONERROR);
        CoUninitialize();
        return 1;
    }
    app.slotsDir = installRoot() / "save" / "slots";
    std::string imported;
    importLegacyProfile(profilePath(), app.slotsDir, app.catalog, imported);
    if (!imported.empty()) {
        SaveGame legacy;
        if (readSave(app.slotsDir, imported, legacy, app.catalog).empty()) {
            legacy.trainer = app.trainerLabel(legacy.profile);
            writeSave(app.slotsDir, legacy);
        }
    }
    Presentation prefs;
    prefs.load((assetsRoot() / "presentation.json").string(), nullptr);
    loadLocale(data / "locale" / "en.json");
    app.settings = loadUserSettings(userSettingsPath(), prefs.musicVolume(), prefs.effectVolume());
    app.applyLanguage();
    app.status = tr("Vence a los cinco en orden.", "Beat all five in order.");
    app.rebuildMenu();

    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = onMessage;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"GallimonWindow";
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    RegisterClassW(&windowClass);

    RECT bounds{0, 0, app.settings.width, app.settings.height};
    AdjustWindowRect(&bounds, WS_OVERLAPPEDWINDOW, FALSE);
    HWND window = CreateWindowW(L"GallimonWindow", L"Gallimon", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                 bounds.right - bounds.left, bounds.bottom - bounds.top, nullptr, nullptr,
                                 windowClass.hInstance, &app);
    app.hwnd = window;
    if (!window || !app.renderer.create(window)) {
        MessageBoxA(nullptr, tr("No se pudo crear Direct2D.", "Direct2D could not be created."), "Gallimon", MB_ICONERROR);
        CoUninitialize();
        return 1;
    }
    app.audio.open();
    app.visuals.load((assetsRoot() / "presentation.json").string(), &app.renderer);
    app.applyAudio();
    if (app.settings.fullscreen) app.applyChrome();
    app.screen.bindAv(&app.visuals, &app.audio);
    ShowWindow(window, SW_SHOW);
    UpdateWindow(window);

    timeBeginPeriod(1);
    LARGE_INTEGER frequency{};
    LARGE_INTEGER previous{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&previous);
    bool running = true;
    while (running) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (!running) break;
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        const double elapsed = frequency.QuadPart > 0 ? static_cast<double>(now.QuadPart - previous.QuadPart) / static_cast<double>(frequency.QuadPart) : 0.016;
        if (elapsed < 1.0 / 60.0) {
            const double remain = 1.0 / 60.0 - elapsed;
            if (remain > 0.002) Sleep(static_cast<DWORD>((remain - 0.001) * 1000.0));
            continue;
        }
        previous = now;
        app.tick(std::min(elapsed, 0.1));
        app.paint();
    }
    timeEndPeriod(1);
    app.audio.close();
    CoUninitialize();
    return 0;
}

int runCheck() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Catalog catalog;
    const std::string error = catalog.load(dataRoot().string());
    if (!error.empty()) {
        std::fprintf(stderr, "%s\n", error.c_str());
        CoUninitialize();
        return 1;
    }
    std::string jsonError;
    const int dataFiles = auditJsonFiles(dataRoot(), jsonError);
    if (!jsonError.empty()) {
        std::fprintf(stderr, "%s\n", jsonError.c_str());
        CoUninitialize();
        return 1;
    }
    const int assetFiles = auditJsonFiles(assetsRoot(), jsonError);
    if (!jsonError.empty()) {
        std::fprintf(stderr, "%s\n", jsonError.c_str());
        CoUninitialize();
        return 1;
    }
    Presentation presentation;
    if (!presentation.load((assetsRoot() / "presentation.json").string(), nullptr)) {
        std::fprintf(stderr, "%s\n", tr("No se pudo leer assets/presentation.json", "Could not read assets/presentation.json"));
        CoUninitialize();
        return 1;
    }
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof(memory);
    double megabytes = 0;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory))) {
        megabytes = static_cast<double>(memory.WorkingSetSize) / (1024.0 * 1024.0);
    }
    std::printf("%s %d. RAM %.1f MB.\n", tr("Gallimon listo. JSON", "Gallimon ready. JSON"), dataFiles + assetFiles, megabytes);
    CoUninitialize();
    return dataFiles > 0 && assetFiles > 0 ? 0 : 1;
}

}  // namespace gallimon

#include "app/ConsoleApp.hpp"
#include "app/WindowApp.hpp"

#include <cstdio>
#include <string>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

void bindConsole(bool create) {
    const HANDLE existing = GetStdHandle(STD_OUTPUT_HANDLE);
    const DWORD kind = existing != nullptr && existing != INVALID_HANDLE_VALUE ? GetFileType(existing) : FILE_TYPE_UNKNOWN;
    if (kind == FILE_TYPE_PIPE || kind == FILE_TYPE_DISK) {
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
        return;
    }
    if (!AttachConsole(ATTACH_PARENT_PROCESS) && !(create && AllocConsole())) return;
    FILE* stream = nullptr;
    freopen_s(&stream, "CONOUT$", "w", stdout);
    freopen_s(&stream, "CONOUT$", "w", stderr);
    freopen_s(&stream, "CONIN$", "r", stdin);
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
}

}  // namespace

int main(int argc, char** argv) {
    bool console = false;
    bool check = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--console") console = true;
        if (arg == "--check") check = true;
    }
    if (check) {
        bindConsole(false);
        return gallimon::runCheck();
    }
    if (console) {
        bindConsole(true);
        return gallimon::runConsole(argc, argv);
    }
    return gallimon::runWindow(argc, argv);
}

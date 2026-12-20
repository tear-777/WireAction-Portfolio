#include <Windows.h>
#include <filesystem>

#include "Engine/Core/Application.h"
#include "Game/Game.h"

int WINAPI WinMain(
    HINSTANCE,
    HINSTANCE,
    LPSTR,
    int)
{
    // Shaders and game assets are deployed alongside the executable. A shortcut
    // or launcher can supply a different working directory.
    wchar_t executable[32768];
    const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (!length || length >= 32768 ||
        !SetCurrentDirectoryW(std::filesystem::path(executable).parent_path().c_str()))
        return 1;

    Application application(1280, 720);
    Game game;

    application.SetCallbacks(
        [&game]() -> bool
        {
            return game.Initialize();
        },
        [&game]()
        {
            game.RunFrame();
        },
        [&game]()
        {
            game.Shutdown();
        });

    application.Run();

    return 0;
}

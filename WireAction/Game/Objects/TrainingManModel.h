#pragma once
#include "../../Engine/Graphics/Model.h"
#include <filesystem>
#include <Windows.h>

inline bool LoadActorModel(Model& model, const wchar_t* asset, bool animated)
{
    wchar_t executable[32768]{};
    const DWORD count = GetModuleFileNameW(nullptr, executable, 32768);
    if (!count || count >= 32768) return false;
    const auto path = std::filesystem::path(executable).parent_path() / asset;
    return model.InitializeImported(path.c_str(), animated);
}

inline bool LoadTrainingManModel(Model& model, bool animated)
{
    return LoadActorModel(model, L"Assets/Models/TrainingMan/man.fbx", animated);
}

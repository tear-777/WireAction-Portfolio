#include "UiFonts.h"
#include "../../ThirdParty/imgui/imgui.h"
#include <cfloat>
#include <filesystem>

namespace
{
    ImFont* displayFace = nullptr;
    ImFont* buttonFace = nullptr;
    ImFont* menuFace = nullptr;
}

void UiFonts::Load()
{
    auto* atlas = ImGui::GetIO().Fonts;
    ImFont* fallback = atlas->Fonts.empty() ? atlas->AddFontDefault() : atlas->Fonts[0];
    const auto load = [&](const char* path) {
        std::error_code error;
        if (std::filesystem::is_regular_file(path, error))
            if (auto* face = atlas->AddFontFromFileTTF(path, 18.f)) return face;
        return fallback;
    };
    displayFace = load("Assets/Fonts/BarlowCondensed-BoldItalic.ttf");
    buttonFace = load("Assets/Fonts/BarlowCondensed-Bold.ttf");
    menuFace = load("Assets/Fonts/DelaGothicOne-Regular.ttf");
}

ImFont* UiFonts::Display() { return displayFace; }
ImFont* UiFonts::Button() { return buttonFace; }
ImFont* UiFonts::Menu() { return menuFace; }

float UiFonts::TextWidth(ImFont* face, float size, const char* text)
{
    return face->CalcTextSizeA(size, FLT_MAX, 0.f, text).x;
}

float UiFonts::GlyphCenterY(ImFont* face, float size, char32_t character)
{
    const auto* glyph = face->GetFontBaked(size)->FindGlyph(static_cast<ImWchar>(character));
    return (glyph->Y0 + glyph->Y1) * .5f;
}

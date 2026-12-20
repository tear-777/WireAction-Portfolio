#pragma once

struct ImFont;

namespace UiFonts
{
    void Load();
    ImFont* Display();
    ImFont* Button();
    ImFont* Menu();
    float TextWidth(ImFont* face, float size, const char* text);
    float GlyphCenterY(ImFont* face, float size, char32_t character);
}

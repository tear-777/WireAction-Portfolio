#pragma once

namespace TitleLogo
{
    inline constexpr float introDuration = 1.05f;
    void Draw(const char* title, float left, float centerY, float scale, float seconds);
    float PromptOpacity(float seconds);
}

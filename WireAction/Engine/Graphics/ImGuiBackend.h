#pragma once
#include <Windows.h>
class Input;

// UI描画基盤は全構成で使用。デバッグ画面のF1切替はDebugのみ。
class ImGuiBackend
{
public:
    static bool Initialize();
    static void BeginFrame(Input& input);
    static void ApplyInputCapture(Input& input);
    static void Render();
    static void Shutdown();
    static bool HandleMessage(HWND window, UINT message, WPARAM wp, LPARAM lp);
    static bool IsDebugOverlayVisible();
    static void SetDebugOverlayVisible(bool visible);
private:
    static inline bool s_debugOverlayVisible = false;
    static inline bool s_toggleRequested = false;
};

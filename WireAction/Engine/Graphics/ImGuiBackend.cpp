#include "ImGuiBackend.h"
#include "Renderer.h"
#include "../Core/Application.h"
#include "../Input/Input.h"
#include "../../ThirdParty/imgui/imgui.h"
#include "../../ThirdParty/imgui/backends/imgui_impl_dx11.h"
#include "../../ThirdParty/imgui/backends/imgui_impl_win32.h"
#include <cfloat>
#include <filesystem>
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

bool ImGuiBackend::Initialize()
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr; // 今回は実行中の調整だけ。ディスクへ保存しない。
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    // ImGui's DX11 backend loads Japanese glyphs on demand from the system font.
    wchar_t windowsDirectory[MAX_PATH]{};
    const UINT length = GetWindowsDirectoryW(windowsDirectory, MAX_PATH);
    if (length > 0 && length < MAX_PATH)
    {
        const auto fonts = std::filesystem::path(windowsDirectory) / L"Fonts";
        for (const auto* filename : { L"meiryo.ttc", L"YuGothR.ttc", L"msgothic.ttc" })
        {
            const auto path = fonts / filename;
            std::error_code error;
            if (!std::filesystem::is_regular_file(path, error)) continue;
            const auto utf8 = path.u8string();
            if (ImGui::GetIO().Fonts->AddFontFromFileTTF(
                reinterpret_cast<const char*>(utf8.c_str()), 18.0f)) break;
        }
    }
    ImGui::StyleColorsDark();
    if (!ImGui_ImplWin32_Init(Application::GetWindow()))
    {
        ImGui::DestroyContext();
        return false;
    }
    if (!ImGui_ImplDX11_Init(Renderer::GetDevice(), Renderer::GetDeviceContext()))
    {
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        return false;
    }
    return true;
}

void ImGuiBackend::BeginFrame(Input& input)
{
    if (!ImGui::GetCurrentContext()) return;
    if (s_toggleRequested)
    {
        s_toggleRequested = false;
        s_debugOverlayVisible = !s_debugOverlayVisible;
        if (s_debugOverlayVisible) input.SetMouseCaptured(false);
    }
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    // ゲームの右ドラッグ中は、中央固定されたカーソルでUIを誤操作しない。
    if (input.IsMouseCaptured()) ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    ImGui::NewFrame();
}

void ImGuiBackend::ApplyInputCapture(Input& input)
{
    if (!ImGui::GetCurrentContext()) return;
    const auto& io = ImGui::GetIO();
    input.ApplyUICapture(s_debugOverlayVisible && io.WantCaptureMouse, s_debugOverlayVisible && io.WantCaptureKeyboard);
}

void ImGuiBackend::Render()
{
    if (!ImGui::GetCurrentContext()) return;
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}

void ImGuiBackend::Shutdown()
{
    if (ImGui::GetCurrentContext())
    {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }
    s_debugOverlayVisible = false;
    s_toggleRequested = false;
}

bool ImGuiBackend::HandleMessage(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (ImGui::GetCurrentContext())
    {
        // 押下イベントを保持し、短いタップも取りこぼさない。リピートは無視する。
#ifdef _DEBUG
        if (message == WM_KEYDOWN && wp == VK_F1 && (lp & (1LL << 30)) == 0)
            s_toggleRequested = !s_toggleRequested;
#endif
        // Captureフラグにかかわらずバックエンドへ渡す。通常のWM_DESTROY等は保持。
        const LRESULT handled = ImGui_ImplWin32_WndProcHandler(window, message, wp, lp);
        return s_debugOverlayVisible && handled != 0;
    }
    return false;
}
bool ImGuiBackend::IsDebugOverlayVisible() { return s_debugOverlayVisible; }
void ImGuiBackend::SetDebugOverlayVisible(bool visible) { s_debugOverlayVisible = visible; }

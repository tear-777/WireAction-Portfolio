#pragma once

#pragma comment(lib, "winmm.lib")

#include <Windows.h>
#include <cstdint>
#include <functional>

/**
 * @brief アプリケーションクラスです。
 * @details
 * ウィンドウの生成、終了処理、メインループを管理します。
 */
class Application
{
public:
    /**
     * @brief デフォルトコンストラクタ。
     */
    Application() = default;

    /**
     * @brief コピーを禁止します。
     */
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    /**
     * @brief ウィンドウサイズを指定して生成します。
     */
    Application(uint32_t width, uint32_t height);

    /**
     * @brief 終了処理を行います。
     */
    ~Application();

    /**
     * @brief アプリケーションを実行します。
     */
    void Run();

    // 初期化処理の型
    using InitializeCallback = std::function<bool()>;

    // 毎フレーム実行する処理の型
    using UpdateCallback = std::function<void()>;

    // 終了処理の型
    using ShutdownCallback = std::function<void()>;

    /**
     * @brief main.cppから実行内容を登録します。
     */
    void SetCallbacks(
        InitializeCallback initialize,
        UpdateCallback update,
        ShutdownCallback shutdown);

    /**
     * @brief ウィンドウの横幅を取得します。
     */
    static uint32_t GetWidth()
    {
        return m_Width;
    }

    /**
     * @brief ウィンドウの縦幅を取得します。
     */
    static uint32_t GetHeight()
    {
        return m_Height;
    }

    /**
     * @brief ウィンドウハンドルを取得します。
     */
    static HWND GetWindow()
    {
        return m_hWnd;
    }

    /**
     * @brief インスタンスハンドルを取得します。
     */
    static HINSTANCE GetHInstance()
    {
        return m_hInst;
    }

    static void SetFullscreen(bool enabled);
    static bool IsFullscreen() { return s_fullscreen; }
    static inline bool startFullscreen = false;
    static inline unsigned displayRevision = 0;

private:
    static inline bool s_fullscreen = false;
    static inline WINDOWPLACEMENT s_windowPlacement{sizeof(WINDOWPLACEMENT)};
    static inline LONG_PTR s_windowStyle = 0;
    // Windows関連
    static HINSTANCE m_hInst;
    static HWND m_hWnd;
    static uint32_t m_Width;
    static uint32_t m_Height;

    // main.cppから登録される処理
    static inline InitializeCallback s_initialize;
    static inline UpdateCallback s_update;
    static inline ShutdownCallback s_shutdown;

    // アプリケーション全体の初期化と終了
    static bool InitApp();
    static void TermApp();

    // Windowsウィンドウの初期化と終了
    static bool InitWnd();
    static void TermWnd();

    // メインループ
    static void MainLoop();

    // Windowsメッセージ処理
    static LRESULT CALLBACK WndProc(
        HWND hWnd,
        UINT msg,
        WPARAM wp,
        LPARAM lp);
};
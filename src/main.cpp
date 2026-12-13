#include "app.h"
#include "platform.h"
#include "screenshot.h"
#include "theme.h"

#include "imgui.h"
#include "imgui_impl_opengl2.h"
#include "imgui_impl_win32.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <GL/gl.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg,
                                                            WPARAM wParam, LPARAM lParam);

namespace {

constexpr const wchar_t* kWindowClass = L"PickaxeWindow";
constexpr const wchar_t* kBaseTitle = L"Pickaxe";

px::App* g_app = nullptr;

struct OpenGLContext {
    HDC deviceContext = nullptr;
    HGLRC renderingContext = nullptr;
};

bool createOpenGLContext(HWND window, OpenGLContext& context) {
    context.deviceContext = GetDC(window);
    if (context.deviceContext == nullptr) {
        return false;
    }

    PIXELFORMATDESCRIPTOR descriptor{};
    descriptor.nSize = sizeof(descriptor);
    descriptor.nVersion = 1;
    descriptor.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    descriptor.iPixelType = PFD_TYPE_RGBA;
    descriptor.cColorBits = 24;
    descriptor.cAlphaBits = 8;
    descriptor.cDepthBits = 24;
    descriptor.cStencilBits = 8;
    descriptor.iLayerType = PFD_MAIN_PLANE;

    const int pixelFormat = ChoosePixelFormat(context.deviceContext, &descriptor);
    if (pixelFormat == 0) {
        return false;
    }
    if (!SetPixelFormat(context.deviceContext, pixelFormat, &descriptor)) {
        return false;
    }
    context.renderingContext = wglCreateContext(context.deviceContext);
    if (context.renderingContext == nullptr) {
        return false;
    }
    if (!wglMakeCurrent(context.deviceContext, context.renderingContext)) {
        return false;
    }

    typedef BOOL(WINAPI * SwapIntervalProc)(int);
    auto swapInterval = reinterpret_cast<SwapIntervalProc>(
        wglGetProcAddress("wglSwapIntervalEXT"));
    if (swapInterval != nullptr) {
        swapInterval(1);
    }
    return true;
}

void destroyOpenGLContext(HWND window, OpenGLContext& context) {
    wglMakeCurrent(nullptr, nullptr);
    if (context.renderingContext != nullptr) {
        wglDeleteContext(context.renderingContext);
        context.renderingContext = nullptr;
    }
    if (context.deviceContext != nullptr) {
        ReleaseDC(window, context.deviceContext);
        context.deviceContext = nullptr;
    }
}

void enableDarkTitleBar(HWND window) {
    const BOOL dark = TRUE;
    constexpr DWORD kDarkModeAttribute = 20; // DWMWA_USE_IMMERSIVE_DARK_MODE
    DwmSetWindowAttribute(window, kDarkModeAttribute, &dark, sizeof(dark));

    constexpr DWORD kCaptionColorAttribute = 35; // DWMWA_CAPTION_COLOR
    const COLORREF captionColor = RGB(20, 24, 30);
    DwmSetWindowAttribute(window, kCaptionColorAttribute, &captionColor,
                          sizeof(captionColor));
}

LRESULT WINAPI windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam)) {
        return 1;
    }

    switch (message) {
    case WM_CLOSE:
        if (g_app != nullptr) {
            g_app->requestClose();
            return 0;
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DROPFILES: {
        const HDROP drop = reinterpret_cast<HDROP>(wParam);
        const UINT count = DragQueryFileW(drop, 0xFFFFFFFFu, nullptr, 0);
        std::vector<std::filesystem::path> files;
        files.reserve(count);
        for (UINT index = 0; index < count; ++index) {
            const UINT length = DragQueryFileW(drop, index, nullptr, 0);
            if (length == 0) {
                continue;
            }
            std::vector<wchar_t> buffer(static_cast<size_t>(length) + 1, L'\0');
            if (DragQueryFileW(drop, index, buffer.data(), length + 1) != 0) {
                files.emplace_back(std::wstring(buffer.data(), length));
            }
        }
        DragFinish(drop);
        if (g_app != nullptr && !files.empty()) {
            g_app->queueDroppedFiles(files);
        }
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

} // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    ImGui_ImplWin32_EnableDpiAwareness();

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    windowClass.hIconSm = LoadIconW(nullptr, IDI_APPLICATION);
    windowClass.hbrBackground = nullptr;
    windowClass.lpszClassName = kWindowClass;
    if (RegisterClassExW(&windowClass) == 0) {
        MessageBoxW(nullptr, L"Could not register the Pickaxe window class.", kBaseTitle,
                    MB_OK | MB_ICONERROR);
        return 1;
    }

    RECT workArea{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    const int workWidth = std::max<LONG>(workArea.right - workArea.left, 640);
    const int workHeight = std::max<LONG>(workArea.bottom - workArea.top, 480);
    const HDC screenContext = GetDC(nullptr);
    const int screenDpi = screenContext != nullptr
                              ? GetDeviceCaps(screenContext, LOGPIXELSX)
                              : 96;
    if (screenContext != nullptr) {
        ReleaseDC(nullptr, screenContext);
    }
    const float dpiScale = std::max(1.0f, static_cast<float>(screenDpi) / 96.0f);
    const int desiredWidth = static_cast<int>(std::round(1480.0f * dpiScale));
    const int desiredHeight = static_cast<int>(std::round(900.0f * dpiScale));
    RECT windowRect{0, 0,
                    std::min(desiredWidth, std::max(640, workWidth - 32)),
                    std::min(desiredHeight, std::max(480, workHeight - 32))};
    AdjustWindowRectEx(&windowRect, WS_OVERLAPPEDWINDOW, FALSE, 0);
    const int windowWidth = std::min<int>(windowRect.right - windowRect.left, workWidth);
    const int windowHeight = std::min<int>(windowRect.bottom - windowRect.top, workHeight);
    const int windowX = workArea.left + (workWidth - windowWidth) / 2;
    const int windowY = workArea.top + (workHeight - windowHeight) / 2;

    HWND window = CreateWindowExW(0, kWindowClass, kBaseTitle, WS_OVERLAPPEDWINDOW,
                                  windowX, windowY, windowWidth, windowHeight, nullptr,
                                  nullptr, instance, nullptr);
    if (window == nullptr) {
        MessageBoxW(nullptr, L"Could not create the Pickaxe window.", kBaseTitle,
                    MB_OK | MB_ICONERROR);
        UnregisterClassW(kWindowClass, instance);
        return 1;
    }

    enableDarkTitleBar(window);
    DragAcceptFiles(window, TRUE);

    OpenGLContext glContext;
    if (!createOpenGLContext(window, glContext)) {
        MessageBoxW(window, L"Could not create an OpenGL context.", kBaseTitle,
                    MB_OK | MB_ICONERROR);
        destroyOpenGLContext(window, glContext);
        DestroyWindow(window);
        UnregisterClassW(kWindowClass, instance);
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;

    ImGui_ImplWin32_InitForOpenGL(window);
    ImGui_ImplOpenGL2_Init();

    const float fontScale = ImGui_ImplWin32_GetDpiScaleForHwnd(window);
    px::theme::applyStyle(fontScale);
    px::theme::loadFonts(fontScale);

    int argumentCount = 0;
    std::filesystem::path initialMap;
    if (LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount)) {
        if (argumentCount > 1) {
            initialMap = std::filesystem::path(arguments[1]);
        }
        LocalFree(arguments);
    }

    std::vector<wchar_t> modulePath(32768, L'\0');
    const DWORD moduleLength =
        GetModuleFileNameW(nullptr, modulePath.data(),
                           static_cast<DWORD>(modulePath.size()));
    std::filesystem::path executableDirectory;
    if (moduleLength > 0) {
        executableDirectory =
            std::filesystem::path(std::wstring(modulePath.data(), moduleLength))
                .parent_path();
    }

    px::App app;
    g_app = &app;
    std::string startupError;
    const std::string initialMapUtf8 =
        initialMap.empty() ? std::string() : px::pathToUtf8(initialMap);
    if (!app.initialize(window, executableDirectory, initialMapUtf8, startupError)) {
        g_app = nullptr;
        app.shutdown();
        ImGui_ImplOpenGL2_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        destroyOpenGLContext(window, glContext);
        MessageBoxW(window,
                    std::wstring(L"Could not initialize the editor.\n\n" +
                                 px::utf8ToPath(startupError).wstring())
                        .c_str(),
                    kBaseTitle, MB_OK | MB_ICONERROR);
        DestroyWindow(window);
        UnregisterClassW(kWindowClass, instance);
        return 1;
    }

    ShowWindow(window, SW_SHOWDEFAULT);
    UpdateWindow(window);
    SetWindowTextW(window, app.windowTitle().c_str());

    const float clearColor[3] = {0.060f, 0.071f, 0.086f};
    std::wstring currentTitle = app.windowTitle();
    bool quit = false;

    while (!quit) {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
            if (message.message == WM_QUIT) {
                quit = true;
                break;
            }
        }
        if (quit) {
            break;
        }
        if (app.wantsQuit()) {
            break;
        }
        if (IsIconic(window)) {
            Sleep(16);
            continue;
        }

        RECT clientRect{};
        GetClientRect(window, &clientRect);
        const int clientWidth = clientRect.right - clientRect.left;
        const int clientHeight = clientRect.bottom - clientRect.top;
        if (clientWidth <= 0 || clientHeight <= 0) {
            Sleep(16);
            continue;
        }

        ImGui_ImplOpenGL2_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        app.frame();

        ImGui::Render();

        glViewport(0, 0, clientWidth, clientHeight);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(clearColor[0], clearColor[1], clearColor[2], 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        app.renderScene();
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
        if (app.screenshotReady()) {
            std::string screenshotError;
            const bool saved = px::captureFramebufferToPng(
                app.screenshotPath(), clientWidth, clientHeight, screenshotError);
            app.finishScreenshot(saved, screenshotError);
        }
        SwapBuffers(glContext.deviceContext);

        const std::wstring title = app.windowTitle();
        if (title != currentTitle) {
            currentTitle = title;
            SetWindowTextW(window, currentTitle.c_str());
        }
    }

    DragAcceptFiles(window, FALSE);
    g_app = nullptr;
    app.shutdown();
    ImGui_ImplOpenGL2_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    destroyOpenGLContext(window, glContext);
    DestroyWindow(window);
    UnregisterClassW(kWindowClass, instance);
    return 0;
}

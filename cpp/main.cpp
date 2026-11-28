// Comets and the Commander for Windows: the web game in its own window. The game isn't rewritten: the exe carries
// the same HTML, CSS, JS and sounds the browser version is made of (packed by pack_game.py), unpacks them once
// per version into %LOCALAPPDATA%\Cursed Entertainment\Comets and the Commander\game, and shows them with
// WebView2 (part of Windows 11). Saves live with it, so they survive moving the exe. Plays offline.
//
//   CometsAndTheCommander.exe          F11 or Alt+Enter: full screen
//   CometsAndTheCommander.exe --dev    with the developer tools (F12)
//
// Build with build.bat (Visual Studio 2022).
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "WebView2.h"
#include "pack.h"

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "version.lib")

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

static const wchar_t TITLE[] = L"Comets and the Commander";
static const wchar_t HOST[] = L"game.cursed";            // the game's own address inside the window
static const int PACK_RESOURCE = 2;

static HWND window;
static ComPtr<ICoreWebView2Controller> controller;
static ComPtr<ICoreWebView2> web;
static bool devTools = false;
static bool fullScreen = false;
static WINDOWPLACEMENT placement = {sizeof(WINDOWPLACEMENT)};

static fs::path dataFolder()
{
    wchar_t path[MAX_PATH];
    SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path);
    fs::path folder = fs::path(path) / L"Cursed Entertainment" / L"Comets and the Commander";
    fs::create_directories(folder);
    return folder;
}

// ---- the game, unpacked from the exe once per version ----
static uint32_t read32(const unsigned char *&p) { uint32_t v; memcpy(&v, p, 4); p += 4; return v; }

static bool unpack(const fs::path &to, std::wstring &error)
{
    std::error_code ec;
    const fs::path stamp = to / L".version";
    {
        std::wifstream in(stamp);
        std::wstring have;
        if (in && std::getline(in, have) && have == PACK_VERSION) return true;       // already this version
    }
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(PACK_RESOURCE), (LPCWSTR)RT_RCDATA);
    HGLOBAL mem = res ? LoadResource(nullptr, res) : nullptr;
    const unsigned char *p = mem ? (const unsigned char *)LockResource(mem) : nullptr;
    const DWORD size = res ? SizeofResource(nullptr, res) : 0;
    if (!p || size < 8 || memcmp(p, "CCPK", 4) != 0) { error = L"The game isn't inside this exe (rebuild it with build.bat)."; return false; }
    const unsigned char *end = p + size;
    p += 4;
    const uint32_t count = read32(p);
    fs::remove_all(to, ec);                      // the old version's files go
    fs::create_directories(to, ec);
    for (uint32_t i = 0; i < count; ++i) {
        if (p + 4 > end) break;
        const uint32_t nameLen = read32(p);
        const std::string name((const char *)p, nameLen);
        p += nameLen;
        const uint32_t len = read32(p);
        if (p + len > end) { error = L"The packed game is cut short."; return false; }
        const fs::path file = to / fs::u8path(name);
        fs::create_directories(file.parent_path(), ec);
        std::ofstream out(file, std::ios::binary);
        out.write((const char *)p, len);
        if (!out) { error = L"Couldn't write " + file.wstring(); return false; }
        p += len;
    }
    std::wofstream(stamp) << PACK_VERSION;
    return true;
}

// ---- full screen: the window loses its frame and covers the monitor ----
static void setFullScreen(bool on)
{
    if (on == fullScreen) return;
    fullScreen = on;
    if (on) {
        GetWindowPlacement(window, &placement);
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongW(window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(window, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
    } else {
        SetWindowLongW(window, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPlacement(window, &placement);
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
}

static void fitWebView()
{
    if (!controller) return;
    RECT r;
    GetClientRect(window, &r);
    controller->put_Bounds(r);
}

static void openOutside(const wchar_t *url) { ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL); }

static bool isGameUrl(const std::wstring &url)
{
    const std::wstring base = std::wstring(L"https://") + HOST + L"/";
    return url.compare(0, base.size(), base) == 0 || url.rfind(L"about:", 0) == 0 || url.rfind(L"data:", 0) == 0;
}

static void failed(const std::wstring &what, HRESULT hr)
{
    wchar_t code[32];
    swprintf(code, 32, L" (0x%08X)", (unsigned)hr);
    if (MessageBoxW(window, (what + code + L"\n\nComets and the Commander needs the Microsoft Edge WebView2 Runtime (part of Windows 11). "
                                         L"Open its download page?").c_str(), TITLE, MB_YESNO | MB_ICONERROR) == IDYES)
        openOutside(L"https://developer.microsoft.com/microsoft-edge/webview2/");
    PostQuitMessage(1);
}

static void startWebView(const fs::path &data, const fs::path &game)
{
    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, (data / L"WebView2").c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [game](HRESULT result, ICoreWebView2Environment *env) -> HRESULT {
                if (FAILED(result) || !env) { failed(L"Couldn't start WebView2", result); return S_OK; }
                env->CreateCoreWebView2Controller(window, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                    [game](HRESULT result, ICoreWebView2Controller *made) -> HRESULT {
                        if (FAILED(result) || !made) { failed(L"Couldn't open the game's view", result); return S_OK; }
                        controller = made;
                        controller->get_CoreWebView2(&web);
                        // the navy behind the page while it loads, not a white flash
                        ComPtr<ICoreWebView2Controller2> c2;
                        if (SUCCEEDED(controller.As(&c2))) c2->put_DefaultBackgroundColor({255, 0x00, 0x17, 0x25});

                        // a game, not a browser: no context menu (right-click gives orders), no zoom, no browser keys
                        ComPtr<ICoreWebView2Settings> settings;
                        web->get_Settings(&settings);
                        settings->put_AreDefaultContextMenusEnabled(FALSE);
                        settings->put_IsZoomControlEnabled(FALSE);
                        settings->put_IsStatusBarEnabled(FALSE);
                        settings->put_AreDevToolsEnabled(devTools);
                        ComPtr<ICoreWebView2Settings3> s3;
                        if (SUCCEEDED(settings.As(&s3))) s3->put_AreBrowserAcceleratorKeysEnabled(devTools);
                        ComPtr<ICoreWebView2Settings4> s4;
                        if (SUCCEEDED(settings.As(&s4))) { s4->put_IsGeneralAutofillEnabled(FALSE); s4->put_IsPasswordAutosaveEnabled(FALSE); }

                        // F11 and Alt+Enter: full screen (the page has the keyboard, so the keys come through here)
                        EventRegistrationToken token;
                        controller->add_AcceleratorKeyPressed(Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
                            [](ICoreWebView2Controller *, ICoreWebView2AcceleratorKeyPressedEventArgs *args) -> HRESULT {
                                COREWEBVIEW2_KEY_EVENT_KIND kind;
                                UINT key;
                                args->get_KeyEventKind(&kind);
                                args->get_VirtualKey(&key);
                                const bool down = kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN || kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN;
                                const bool alt = kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN;
                                if (down && (key == VK_F11 || (alt && key == VK_RETURN))) {
                                    COREWEBVIEW2_PHYSICAL_KEY_STATUS st;
                                    args->get_PhysicalKeyStatus(&st);
                                    if (!st.WasKeyDown) setFullScreen(!fullScreen);
                                    args->put_Handled(TRUE);
                                }
                                return S_OK;
                            }).Get(), &token);
                        // the page asking for full screen (a fullscreen button, if it ever has one)
                        web->add_ContainsFullScreenElementChanged(Callback<ICoreWebView2ContainsFullScreenElementChangedEventHandler>(
                            [](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
                                BOOL full = FALSE;
                                sender->get_ContainsFullScreenElement(&full);
                                setFullScreen(full != FALSE);
                                return S_OK;
                            }).Get(), &token);
                        // links out of the game (Ko-fi, the Cursed site) open in the real browser
                        web->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                            [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *args) -> HRESULT {
                                LPWSTR uri = nullptr;
                                args->get_Uri(&uri);
                                if (uri) { openOutside(uri); CoTaskMemFree(uri); }
                                args->put_Handled(TRUE);
                                return S_OK;
                            }).Get(), &token);
                        web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
                            [](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
                                LPWSTR uri = nullptr;
                                args->get_Uri(&uri);
                                if (uri && !isGameUrl(uri)) { args->put_Cancel(TRUE); openOutside(uri); }
                                if (uri) CoTaskMemFree(uri);
                                return S_OK;
                            }).Get(), &token);

                        // the unpacked game, served at https://game.cursed/ (a real address: saves and sounds work)
                        ComPtr<ICoreWebView2_3> w3;
                        if (FAILED(web.As(&w3))) { failed(L"This WebView2 is too old", E_NOINTERFACE); return S_OK; }
                        w3->SetVirtualHostNameToFolderMapping(HOST, game.c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
                        fitWebView();
                        web->Navigate((std::wstring(L"https://") + HOST + L"/index.html").c_str());
                        controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
                        return S_OK;
                    }).Get());
                return S_OK;
            }).Get());
    if (FAILED(hr)) failed(L"Couldn't start WebView2", hr);
}

static LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_SIZE: fitWebView(); return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE && controller) controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        break;
    case WM_GETMINMAXINFO: ((MINMAXINFO *)lp)->ptMinTrackSize = {800, 520}; return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int)
{
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i) if (std::wstring(argv[i]) == L"--dev") devTools = true;
    LocalFree(argv);

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    const fs::path data = dataFolder(), game = data / L"game";
    std::wstring error;
    if (!unpack(game, error)) { MessageBoxW(nullptr, error.c_str(), TITLE, MB_ICONERROR); return 1; }

    WNDCLASSEXW wc = {sizeof(wc)};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    wc.hbrBackground = CreateSolidBrush(RGB(0x00, 0x17, 0x25));
    wc.lpszClassName = L"CometsAndTheCommander";
    RegisterClassExW(&wc);
    window = CreateWindowExW(0, wc.lpszClassName, TITLE, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1400, 860,
                             nullptr, nullptr, inst, nullptr);
    ShowWindow(window, SW_SHOWMAXIMIZED);
    UpdateWindow(window);
    startWebView(data, game);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0)) { TranslateMessage(&m); DispatchMessageW(&m); }
    CoUninitialize();
    return (int)m.wParam;
}

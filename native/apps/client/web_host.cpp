#include "web_host.hpp"

#include "av/core/log.hpp"

#include <wrl.h>
#include <wrl/event.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>
#include <nlohmann/json.hpp>
#include <shellapi.h>
#include <shobjidl.h>
#include <softpub.h>
#include <urlmon.h>
#include <wintrust.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace aimval {
namespace {

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using nlohmann::json;

constexpr wchar_t kClass[] = L"openVaim.Shell";
constexpr UINT WM_CORE_LINE = WM_APP + 1;  // aim-core sent a line
constexpr UINT WM_CORE_GONE = WM_APP + 2;  // aim-core's output ended
constexpr UINT WM_ROUND = WM_APP + 3;      // wParam: the round window covers the menu
constexpr UINT WM_FINISH = WM_APP + 4;     // the engine is done
constexpr UINT WM_ENGINE_FAILED = WM_APP + 5;
constexpr UINT WM_RUNTIME_DONE = WM_APP + 6; // the WebView2 setup ended (wParam: it worked)
constexpr UINT_PTR kFinishTimer = 1;

std::wstring wide(std::string_view text)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring out(std::size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), out.data(), n);
    return out;
}

std::string narrow(std::wstring_view text)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(std::size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), out.data(), n, nullptr, nullptr);
    return out;
}

void note(const std::string& text) { av::log(av::LogLevel::info, "web-host: " + text); }

std::string hex(HRESULT hr)
{
    char text[16]{};
    std::snprintf(text, sizeof(text), "0x%08lX", static_cast<unsigned long>(hr));
    return text;
}

struct Handle {
    HANDLE value{};
    ~Handle() { reset(); }
    void reset(HANDLE next = nullptr)
    {
        if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value);
        value = next;
    }
};

// "http://localhost:8137/..." -> "http://localhost:8137"
std::wstring origin_of(const std::wstring& url)
{
    const auto host = url.find(L"://");
    if (host == url.npos) return {};
    return url.substr(0, url.find(L'/', host + 3));
}

bool same_origin(const std::wstring& url, const std::wstring& origin)
{
    return !origin.empty() && url.starts_with(origin) &&
        (url.size() == origin.size() || url[origin.size()] == L'/');
}

// webview2-runtime-v1: Windows 10 PCs can lack the WebView2 runtime (Windows 11 has it). Microsoft's own small setup
// installs it; it is only run when its signature is valid and Microsoft's.
bool signed_by_microsoft(const std::wstring& file)
{
    WINTRUST_FILE_INFO info{sizeof(info), file.c_str(), nullptr, nullptr};
    WINTRUST_DATA data{};
    data.cbStruct = sizeof(data);
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &info;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    bool ok = WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data) == ERROR_SUCCESS;
    if (ok) {
        wchar_t name[256]{};
        const auto* provider = WTHelperProvDataFromStateData(data.hWVTStateData);
        auto* signer = provider ? WTHelperGetProvSignerFromChain(const_cast<CRYPT_PROVIDER_DATA*>(provider), 0, FALSE, 0) : nullptr;
        const auto* cert = signer ? WTHelperGetProvCertFromChain(signer, 0) : nullptr;
        ok = cert && CertGetNameStringW(cert->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, name, 256) > 1 &&
            std::wstring_view(name) == L"Microsoft Corporation";
    }
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data);
    return ok;
}

bool install_runtime()
{
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    const auto file = std::wstring(temp) + L"openVaim-WebView2Setup-" + std::to_wstring(GetCurrentProcessId()) + L".exe";
    bool ok = false;
    if (const auto hr = URLDownloadToFileW(nullptr, L"https://go.microsoft.com/fwlink/p/?LinkId=2124703", file.c_str(), 0, nullptr); FAILED(hr)) {
        note("WebView2 setup download: " + hex(hr));
    } else if (!signed_by_microsoft(file)) {
        note("WebView2 setup has no valid Microsoft signature; not started");
    } else {
        std::wstring command = L"\"" + file + L"\" /install"; // shows Microsoft's own progress window
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION info{};
        if (CreateProcessW(file.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &info)) {
            WaitForSingleObject(info.hProcess, INFINITE);
            DWORD code = 1;
            GetExitCodeProcess(info.hProcess, &code);
            CloseHandle(info.hThread);
            CloseHandle(info.hProcess);
            note("WebView2 setup ended, code " + std::to_string(code));
            ok = code == 0;
        }
    }
    DeleteFileW(file.c_str());
    return ok;
}

BOOL CALLBACK add_display(HMONITOR monitor, HDC, LPRECT, LPARAM data)
{
    auto& list = *reinterpret_cast<json*>(data);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) return TRUE;
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    (void)EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode);
    const auto& r = info.rcMonitor;
    list.push_back({{"id", list.size() + 1}, {"primary", (info.dwFlags & MONITORINFOF_PRIMARY) != 0},
                    {"displayFrequency", mode.dmDisplayFrequency > 1 ? mode.dmDisplayFrequency : 0},
                    {"scaleFactor", GetDpiForSystem() / 96.0},
                    {"bounds", {{"x", r.left}, {"y", r.top}, {"width", r.right - r.left}, {"height", r.bottom - r.top}}}});
    return TRUE;
}

}

struct WebHost::Impl {
    WebHostOptions options;
    std::thread thread, reader, watcher, runtime;
    DWORD thread_id{};

    std::mutex mutex;
    std::condition_variable changed;
    HWND hwnd{};
    bool started{}, start_failed{};
    std::optional<WebEngineStart> engine;
    bool no_engine{}; // closed before the engine was wanted
    std::deque<std::string> lines;
    std::string failure;

    // Below: menu thread only.
    Handle job, process, core_in, core_out;
    ComPtr<ICoreWebView2Environment> environment;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> view;
    json ready;
    std::wstring origin;
    bool wanted_visible{}, fullscreen{}, maximized{}, in_round{}, closing{}, core_gone{}, finishing{}, relaunch{}, runtime_tried{}, error_shown{};
    WINDOWPLACEMENT normal{sizeof(WINDOWPLACEMENT)};
    json last_state;

    // ---- aim-core ----
    void start_core()
    {
        SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
        Handle child_in, child_out, child_log;
        if (!CreatePipe(&child_in.value, &core_in.value, &inherit, 0) ||
            !CreatePipe(&core_out.value, &child_out.value, &inherit, 1 << 20)) {
            throw std::runtime_error("CreatePipe failed");
        }
        SetHandleInformation(core_in.value, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(core_out.value, HANDLE_FLAG_INHERIT, 0);
        child_log.value = CreateFileW(options.log.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                                      CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (child_log.value == INVALID_HANDLE_VALUE) { // a folder without write access: no log, still play
            child_log.reset(CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                                        OPEN_EXISTING, 0, nullptr));
        }

        // Only these three handles go to the child.
        HANDLE give[]{child_in.value, child_out.value, child_log.value};
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        std::vector<std::byte> storage(size);
        const auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (!InitializeProcThreadAttributeList(list, 1, 0, &size) ||
            !UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, give, sizeof(give), nullptr, nullptr)) {
            throw std::runtime_error("Cannot prepare the background program");
        }
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = give[0];
        startup.StartupInfo.hStdOutput = give[1];
        startup.StartupInfo.hStdError = give[2];
        startup.lpAttributeList = list;
        std::wstring command = L"\"" + options.node.wstring() + L"\" aim-core.js --host";
        if (!options.core_args.empty()) command += L" " + options.core_args;
        PROCESS_INFORMATION info{};
        const BOOL ok = CreateProcessW(options.node.c_str(), command.data(), nullptr, nullptr, TRUE,
                                       CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, nullptr,
                                       options.app.c_str(), &startup.StartupInfo, &info);
        const auto error = GetLastError();
        DeleteProcThreadAttributeList(list);
        if (!ok) throw std::runtime_error("Cannot start node.exe (error " + std::to_string(error) + ")");
        process.reset(info.hProcess);
        // If this program is killed, Windows ends aim-core too. What aim-core opens (browser, Explorer) is left alone.
        job.reset(CreateJobObjectW(nullptr, nullptr));
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
        SetInformationJobObject(job.value, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
        AssignProcessToJobObject(job.value, process.value);
        ResumeThread(info.hThread);
        CloseHandle(info.hThread);

        reader = std::thread([this, out = core_out.value, target = hwnd] {
            std::string pending;
            std::vector<char> buffer(1 << 16);
            DWORD got = 0;
            while (ReadFile(out, buffer.data(), DWORD(buffer.size()), &got, nullptr) && got) {
                pending.append(buffer.data(), got);
                std::size_t from = 0;
                for (auto end = pending.find('\n'); end != pending.npos; end = pending.find('\n', from)) {
                    {
                        std::scoped_lock lock(mutex);
                        lines.push_back(pending.substr(from, end - from));
                    }
                    PostMessageW(target, WM_CORE_LINE, 0, 0);
                    from = end + 1;
                }
                pending.erase(0, from);
            }
            PostMessageW(target, WM_CORE_GONE, 0, 0);
        });
        // The output can stay open after aim-core ended (a program it started holds it), so watch the process too.
        watcher = std::thread([child = process.value, target = hwnd] {
            WaitForSingleObject(child, INFINITE);
            Sleep(100); // its last lines first
            PostMessageW(target, WM_CORE_GONE, 0, 0);
        });
    }

    void tell(const json& message)
    {
        if (!core_in.value) return;
        const auto line = message.dump(-1, ' ', false, json::error_handler_t::replace) + '\n';
        DWORD written = 0;
        (void)WriteFile(core_in.value, line.data(), DWORD(line.size()), &written, nullptr);
    }

    void tell_displays()
    {
        json list = json::array();
        EnumDisplayMonitors(nullptr, nullptr, add_display, reinterpret_cast<LPARAM>(&list));
        if (!list.empty()) tell({{"type", "displays"}, {"list", list}});
    }

    void tell_state()
    {
        if (!core_in.value) return;
        RECT r{};
        GetWindowRect(hwnd, &r);
        json state{{"type", "window"}, {"hwnd", std::to_string(reinterpret_cast<std::uintptr_t>(hwnd))},
                   {"focused", GetForegroundWindow() == hwnd}, {"visible", IsWindowVisible(hwnd) != FALSE},
                   {"minimized", IsIconic(hwnd) != FALSE}, {"fullscreen", fullscreen},
                   {"maximized", !fullscreen && (maximized || IsZoomed(hwnd))},
                   {"bounds", {{"x", r.left}, {"y", r.top}, {"width", r.right - r.left}, {"height", r.bottom - r.top}}}};
        if (state == last_state) return;
        last_state = state;
        tell(state);
    }

    void on_line(const std::string& line)
    {
        const auto m = json::parse(line, nullptr, false);
        if (!m.is_object()) return;
        const auto type = m.value("type", "");
        if (type == "ready") {
            ready = m;
            origin = origin_of(wide(m.value("url", "")));
            create_view();
        } else if (type == "engine") {
            WebEngineStart start{wide(m.value("pipe", "")), {}};
            if (m.contains("env") && m["env"].is_object()) {
                for (const auto& [key, value] : m["env"].items()) {
                    if (value.is_string()) start.env.emplace_back(wide(key), wide(value.get<std::string>()));
                }
            }
            std::scoped_lock lock(mutex);
            engine = std::move(start);
            changed.notify_all();
        } else if (type == "window") {
            window_op(m);
        } else if (type == "dialog") {
            show_dialog(m);
        } else if (type == "navigate") {
            const auto url = wide(m.value("url", ""));
            if (view && same_origin(url, origin)) (void)view->Navigate(url.c_str());
        } else if (type == "relaunch") {
            relaunch = true;
        }
        // "flush-storage": WebView2 has no such call; it writes localStorage itself. "exit": the output ends next.
    }

    // ---- window ----
    void place_fullscreen()
    {
        MONITORINFO info{sizeof(info)};
        if (options.offscreen || !GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info)) return;
        const auto& r = info.rcMonitor;
        SetWindowPos(hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    void set_fullscreen(bool on)
    {
        if (on == fullscreen) return;
        const LONG_PTR shown = GetWindowLongPtrW(hwnd, GWL_STYLE) & (WS_VISIBLE | WS_MINIMIZE);
        if (on) {
            GetWindowPlacement(hwnd, &normal);
            fullscreen = true;
            SetWindowLongPtrW(hwnd, GWL_STYLE, LONG_PTR(WS_POPUP | WS_CLIPCHILDREN) | shown);
            place_fullscreen();
        } else {
            fullscreen = false;
            SetWindowLongPtrW(hwnd, GWL_STYLE, LONG_PTR(WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN) | shown);
            if (!shown) normal.showCmd = SW_HIDE;
            SetWindowPlacement(hwnd, &normal);
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
    }

    // width 0: back to the normal window. Else a small fixed window (first-start download), in 96-dpi pixels.
    void set_size(int width, int height)
    {
        const LONG_PTR shown = GetWindowLongPtrW(hwnd, GWL_STYLE) & (WS_VISIBLE | WS_MINIMIZE);
        LONG_PTR style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
        if (width) style &= ~LONG_PTR(WS_THICKFRAME | WS_MAXIMIZEBOX);
        MONITORINFO info{sizeof(info)};
        if (options.offscreen || !GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info)) return;
        const RECT& r = info.rcWork;
        const UINT dpi = GetDpiForWindow(hwnd);
        RECT want{0, 0, MulDiv(width, dpi, 96), MulDiv(height, dpi, 96)};
        if (width) AdjustWindowRectExForDpi(&want, DWORD(style), FALSE, DWORD(GetWindowLongPtrW(hwnd, GWL_EXSTYLE)), dpi);
        else want = {0, 0, (r.right - r.left) * 4 / 5, (r.bottom - r.top) * 4 / 5};
        const int w = want.right - want.left, h = want.bottom - want.top;
        SetWindowLongPtrW(hwnd, GWL_STYLE, style | shown);
        SetWindowPos(hwnd, nullptr, r.left + (r.right - r.left - w) / 2, r.top + (r.bottom - r.top - h) / 2, w, h,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    void focus_page()
    {
        if (controller && !in_round && !options.offscreen) (void)controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    }

    void show_view(bool on)
    {
        if (controller) (void)controller->put_IsVisible(on ? TRUE : FALSE);
    }

    void window_op(const json& m)
    {
        const auto op = m.value("op", "");
        if (op == "show") {
            wanted_visible = true;
            if (options.offscreen) ShowWindow(hwnd, SW_SHOWNOACTIVATE);
            else if (!IsWindowVisible(hwnd)) {
                ShowWindow(hwnd, !fullscreen && maximized ? SW_SHOWMAXIMIZED : SW_SHOW);
                SetForegroundWindow(hwnd);
                focus_page();
            }
        } else if (op == "focus") {
            if (options.offscreen || !IsWindowVisible(hwnd)) return;
            if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
            focus_page();
        } else if (op == "focus-page") {
            focus_page();
        } else if (op == "fullscreen") {
            set_fullscreen(m.value("fullscreen", false));
        } else if (op == "size") {
            if (!fullscreen) set_size(std::clamp(m.value("width", 0), 0, 4000), std::clamp(m.value("height", 0), 0, 4000));
        } else if (op == "hide") {
            ShowWindow(hwnd, SW_HIDE);
        } else if (op == "maximize") {
            maximized = true;
            if (IsWindowVisible(hwnd) && !fullscreen && !options.offscreen) ShowWindow(hwnd, SW_MAXIMIZE);
        } else if (op == "restore") {
            if (!options.offscreen) ShowWindow(hwnd, SW_RESTORE);
        } else if (op == "devtools") {
            if (view) (void)view->OpenDevToolsWindow();
        } else if (op == "close") {
            closing = true;
            ShowWindow(hwnd, SW_HIDE);
            close_view();
        }
        tell_state();
    }

    // ---- web view ----
    void close_view()
    {
        if (controller) (void)controller->Close();
        view.Reset();
        controller.Reset();
        environment.Reset();
    }

    void view_failed(const std::string& what)
    {
        note(what);
        const auto text = L"openVaim could not open its menus.\n\n" + wide(what) +
            L"\n\nInstall or repair \"Microsoft Edge WebView2 Runtime\" and start openVaim again.";
        if (!options.offscreen) MessageBoxW(hwnd, text.c_str(), L"openVaim", MB_OK | MB_ICONERROR);
        tell({{"type", "close"}});
    }

    // True: Microsoft's setup is running and create_view() is called again after it.
    bool offer_runtime(HRESULT result)
    {
        if (result != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) || runtime_tried || options.offscreen) return false;
        runtime_tried = true;
        if (MessageBoxW(hwnd, L"openVaim shows its menus with Microsoft Edge WebView2, a free part of Windows that is missing on "
                        L"this PC.\n\nDownload it from Microsoft and install it now? This takes about a minute.",
                        L"openVaim", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) return false;
        runtime = std::thread([target = hwnd] {
            const bool ok = install_runtime();
            PostMessageW(target, WM_RUNTIME_DONE, ok, 0);
        });
        return true;
    }

    void create_view()
    {
        auto settings = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
        // The same Chromium switches main.js gives Electron. Occlusion tracking is off so the pause and results pages
        // paint while the round's last frame still covers them.
        std::wstring switches = L"--disable-features=CalculateNativeWinOcclusion";
        if (ready.contains("switches") && ready["switches"].is_array()) {
            for (const auto& s : ready["switches"]) if (s.is_string()) switches += L" --" + wide(s.get<std::string>());
        }
        (void)settings->put_AdditionalBrowserArguments(switches.c_str());
        const auto profile = std::filesystem::path(wide(ready.value("profile", ""))) / L"webview2";
        std::error_code ignored;
        std::filesystem::create_directories(profile, ignored);
        const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, profile.c_str(), settings.Get(),
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                [this](HRESULT result, ICoreWebView2Environment* made) -> HRESULT {
                    if (closing) return S_OK;
                    if (FAILED(result) || !made) {
                        if (!offer_runtime(result)) view_failed("WebView2 environment: " + hex(result));
                        return S_OK;
                    }
                    environment = made;
                    const HRESULT started = made->CreateCoreWebView2Controller(hwnd,
                        Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                            [this](HRESULT r, ICoreWebView2Controller* c) -> HRESULT {
                                if (closing) { if (c) (void)c->Close(); return S_OK; }
                                if (FAILED(r) || !c) { view_failed("WebView2 view: " + hex(r)); return S_OK; }
                                controller = c;
                                set_up_view();
                                return S_OK;
                            }).Get());
                    if (FAILED(started)) view_failed("WebView2 view: " + hex(started));
                    return S_OK;
                }).Get());
        if (FAILED(hr) && !offer_runtime(hr)) view_failed("WebView2: " + hex(hr));
    }

    void set_up_view()
    {
        (void)controller->get_CoreWebView2(&view);
        if (!view) { view_failed("WebView2 view is empty"); return; }
        ComPtr<ICoreWebView2Controller2> c2;
        if (SUCCEEDED(controller.As(&c2))) (void)c2->put_DefaultBackgroundColor({255, 0x0f, 0x19, 0x23});
        fit();

        ComPtr<ICoreWebView2Settings> s;
        (void)view->get_Settings(&s);
        if (s) {
            (void)s->put_AreDefaultContextMenusEnabled(FALSE);
            (void)s->put_IsStatusBarEnabled(FALSE);
            (void)s->put_IsZoomControlEnabled(FALSE);
            (void)s->put_IsBuiltInErrorPageEnabled(FALSE);
            ComPtr<ICoreWebView2Settings2> s2;
            LPWSTR agent = nullptr;
            // main.js knows the game's own window by this name.
            if (SUCCEEDED(s.As(&s2)) && SUCCEEDED(s2->get_UserAgent(&agent)) && agent) {
                (void)s2->put_UserAgent((std::wstring(agent) + L" openVaim-WebView/1").c_str());
                CoTaskMemFree(agent);
            }
            ComPtr<ICoreWebView2Settings3> s3;
            if (SUCCEEDED(s.As(&s3))) (void)s3->put_AreBrowserAcceleratorKeysEnabled(FALSE); // no reload, find or print
            ComPtr<ICoreWebView2Settings4> s4;
            if (SUCCEEDED(s.As(&s4))) {
                (void)s4->put_IsPasswordAutosaveEnabled(FALSE);
                (void)s4->put_IsGeneralAutofillEnabled(FALSE);
            }
            ComPtr<ICoreWebView2Settings5> s5;
            if (SUCCEEDED(s.As(&s5))) (void)s5->put_IsPinchZoomEnabled(FALSE);
            ComPtr<ICoreWebView2Settings6> s6;
            if (SUCCEEDED(s.As(&s6))) (void)s6->put_IsSwipeNavigationEnabled(FALSE);
        }

        EventRegistrationToken token{};
        // The view only ever shows the game's own server. Outside links go through desktop-bridge.js to the browser.
        (void)view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                LPWSTR uri = nullptr;
                if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                    if (!same_origin(uri, origin)) (void)args->put_Cancel(TRUE);
                    CoTaskMemFree(uri);
                }
                return S_OK;
            }).Get(), &token);
        (void)view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                return args->put_Handled(TRUE);
            }).Get(), &token);
        (void)view->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT {
                LPWSTR uri = nullptr;
                COREWEBVIEW2_PERMISSION_KIND kind{};
                (void)args->get_PermissionKind(&kind);
                bool allow = false;
                if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                    // Pasting a drill or playlist code; nothing else asks.
                    allow = kind == COREWEBVIEW2_PERMISSION_KIND_CLIPBOARD_READ && same_origin(uri, origin);
                    CoTaskMemFree(uri);
                }
                return args->put_State(allow ? COREWEBVIEW2_PERMISSION_STATE_ALLOW : COREWEBVIEW2_PERMISSION_STATE_DENY);
            }).Get(), &token);
        (void)view->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
                COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
                (void)args->get_ProcessFailedKind(&kind);
                note("WebView2 process failed, kind " + std::to_string(int(kind)));
                if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED && view) (void)view->Reload();
                else if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED && !closing) {
                    // Everything of the view is gone: a new one opens the lobby again.
                    close_view();
                    create_view();
                }
                return S_OK;
            }).Get(), &token);

        const auto url = wide(ready.value("url", ""));
        const HRESULT hr = view->AddScriptToExecuteOnDocumentCreated(wide(ready.value("script", "")).c_str(),
            Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
                [this, url](HRESULT result, LPCWSTR) -> HRESULT {
                    if (FAILED(result)) view_failed("WebView2 script: " + hex(result));
                    else if (view) (void)view->Navigate(url.c_str());
                    return S_OK;
                }).Get());
        if (FAILED(hr)) { view_failed("WebView2 script: " + hex(hr)); return; }
        show_view(!in_round);
        note("menu view ready");
    }

    void fit()
    {
        if (!controller || IsIconic(hwnd)) return;
        RECT r{};
        GetClientRect(hwnd, &r);
        (void)controller->put_Bounds(r);
    }

    // ---- dialogs (Electron's option and result shapes) ----
    void show_dialog(const json& m)
    {
        const auto kind = m.value("kind", "");
        const auto o = m.value("options", json::object());
        const auto text = [&](const char* key) { return o.contains(key) && o[key].is_string() ? wide(o[key].get<std::string>()) : std::wstring(); };
        json value;
        if (kind == "open") value = open_dialog(o, text("title"), text("defaultPath"));
        else {
            const bool error = kind == "error";
            error_shown = error_shown || error;
            auto body = error ? text("content") : text("message");
            if (!text("detail").empty()) body += L"\n\n" + text("detail");
            const auto title = text("title");
            const UINT icon = error || o.value("type", "") == "error" ? MB_ICONERROR : o.value("type", "") == "warning" ? MB_ICONWARNING : MB_ICONINFORMATION;
            if (!options.offscreen) MessageBoxW(hwnd, body.c_str(), title.empty() ? L"openVaim" : title.c_str(), MB_OK | icon);
            value = {{"response", 0}, {"checkboxChecked", false}};
        }
        if (m.contains("id")) tell({{"type", "reply"}, {"id", m["id"]}, {"value", value}});
        focus_page();
    }

    json open_dialog(const json& o, const std::wstring& title, const std::wstring& start)
    {
        const json canceled{{"canceled", true}, {"filePaths", json::array()}};
        ComPtr<IFileOpenDialog> dialog;
        if (options.offscreen || FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return canceled;
        const auto has = [&](const char* name) {
            const auto it = o.find("properties");
            return it != o.end() && it->is_array() && std::ranges::find(*it, json(name)) != it->end();
        };
        FILEOPENDIALOGOPTIONS flags{};
        (void)dialog->GetOptions(&flags);
        flags |= FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR;
        if (has("openDirectory")) flags |= FOS_PICKFOLDERS;
        if (has("multiSelections")) flags |= FOS_ALLOWMULTISELECT;
        (void)dialog->SetOptions(flags);
        if (!title.empty()) (void)dialog->SetTitle(title.c_str());
        if (!start.empty()) {
            ComPtr<IShellItem> folder;
            if (SUCCEEDED(SHCreateItemFromParsingName(std::filesystem::path(start).make_preferred().c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
                (void)dialog->SetFolder(folder.Get());
            }
        }
        std::vector<std::pair<std::wstring, std::wstring>> filters;
        if (const auto it = o.find("filters"); it != o.end() && it->is_array() && !has("openDirectory")) {
            for (const auto& f : *it) {
                std::wstring pattern;
                for (const auto& e : f.value("extensions", json::array())) {
                    if (e.is_string()) pattern += (pattern.empty() ? L"*." : L";*.") + wide(e.get<std::string>());
                }
                if (!pattern.empty()) filters.emplace_back(wide(f.value("name", "")), pattern);
            }
        }
        std::vector<COMDLG_FILTERSPEC> specs;
        for (const auto& [name, pattern] : filters) specs.push_back({name.c_str(), pattern.c_str()});
        if (!specs.empty()) (void)dialog->SetFileTypes(UINT(specs.size()), specs.data());
        if (FAILED(dialog->Show(hwnd))) return canceled;
        ComPtr<IShellItemArray> items;
        DWORD count = 0;
        if (FAILED(dialog->GetResults(&items)) || FAILED(items->GetCount(&count))) return canceled;
        json paths = json::array();
        for (DWORD i = 0; i < count; ++i) {
            ComPtr<IShellItem> item;
            LPWSTR path = nullptr;
            if (SUCCEEDED(items->GetItemAt(i, &item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                paths.push_back(narrow(path));
                CoTaskMemFree(path);
            }
        }
        return {{"canceled", paths.empty()}, {"filePaths", paths}};
    }

    // ---- end ----
    void on_core_gone()
    {
        if (core_gone) return;
        core_gone = true;
        core_in.reset();
        WaitForSingleObject(process.value, 2000);
        DWORD code = 0;
        GetExitCodeProcess(process.value, &code);
        note("aim-core ended, code " + std::to_string(code));
        const bool never_ready = ready.is_null();
        {
            std::scoped_lock lock(mutex);
            if (!engine) no_engine = true;
            changed.notify_all();
        }
        if (!closing) {
            ShowWindow(hwnd, SW_HIDE);
            close_view();
            if (never_ready && error_shown) {
                // It said why itself, for example that its port is taken.
            } else if (never_ready && code == 0) {
                // Another copy uses this player data (main.js asks for the single-instance lock): show that one.
                const HWND other = FindWindowExW(nullptr, nullptr, kClass, nullptr) == hwnd
                    ? FindWindowExW(nullptr, hwnd, kClass, nullptr) : FindWindowExW(nullptr, nullptr, kClass, nullptr);
                if (options.offscreen) {}
                else if (other) { if (IsIconic(other)) ShowWindow(other, SW_RESTORE); SetForegroundWindow(other); }
                else MessageBoxW(nullptr, L"openVaim is already running.", L"openVaim", MB_OK | MB_ICONINFORMATION);
            } else if (code != 0 && !options.offscreen) {
                relaunch = MessageBoxW(nullptr, L"openVaim's background program stopped unexpectedly.\n\nStart openVaim again?",
                                       L"openVaim", MB_YESNO | MB_ICONERROR) == IDYES;
            }
            closing = true;
        }
        // The engine leaves by itself once its pipe closes; while it is still setting up it cannot hear that.
        SetTimer(hwnd, kFinishTimer, 4000, nullptr);
        if (finishing) DestroyWindow(hwnd);
    }

    void start_again() const
    {
        std::wstring command = GetCommandLineW();
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION info{};
        if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &info)) {
            AllowSetForegroundWindow(info.dwProcessId);
            CloseHandle(info.hThread);
            CloseHandle(info.hProcess);
        }
    }

    LRESULT handle(UINT message, WPARAM wp, LPARAM lp)
    {
        switch (message) {
        case WM_CORE_LINE:
            for (;;) {
                std::string line;
                {
                    std::scoped_lock lock(mutex);
                    if (lines.empty()) break;
                    line = std::move(lines.front());
                    lines.pop_front();
                }
                try { on_line(line); } catch (const std::exception& e) { note(std::string("message: ") + e.what()); }
            }
            return 0;
        case WM_CORE_GONE: on_core_gone(); return 0;
        case WM_ROUND:
            in_round = wp != 0;
            show_view(!in_round);
            return 0;
        case WM_RUNTIME_DONE:
            if (runtime.joinable()) runtime.join();
            if (closing) return 0;
            if (wp) create_view();
            else view_failed("Microsoft Edge WebView2 could not be installed");
            return 0;
        case WM_ENGINE_FAILED: {
            std::string why;
            { std::scoped_lock lock(mutex); why = failure; }
            tell({{"type", "engine-failed"}, {"msg", why}});
            in_round = false;
            show_view(true);
            return 0;
        }
        case WM_FINISH:
            finishing = true;
            if (core_gone) DestroyWindow(hwnd);
            else {
                closing = true;
                ShowWindow(hwnd, SW_HIDE);
                close_view();
                core_in.reset(); // aim-core quits when this closes
                SetTimer(hwnd, kFinishTimer, 4000, nullptr);
            }
            return 0;
        case WM_TIMER:
            if (wp == kFinishTimer) {
                if (relaunch) start_again();
                TerminateProcess(GetCurrentProcess(), 0); // something never finished; nothing left to save
            }
            return 0;
        case WM_CLOSE:
            if (core_gone || !core_in.value) return 0;
            tell({{"type", "close"}});
            return 0;
        case WM_ENDSESSION:
            if (wp) { core_in.reset(); WaitForSingleObject(process.value, 2000); }
            return 0;
        case WM_SIZE:
            fit();
            if (wp == SIZE_MAXIMIZED) maximized = true;
            else if (wp == SIZE_RESTORED && !fullscreen && IsWindowVisible(hwnd)) maximized = false;
            tell_state();
            return 0;
        case WM_MOVE:
            if (controller) (void)controller->NotifyParentWindowPositionChanged();
            tell_state();
            return 0;
        case WM_ACTIVATE: {
            const auto result = DefWindowProcW(hwnd, message, wp, lp);
            PostMessageW(hwnd, WM_NULL, 0, 0);
            tell_state();
            return result;
        }
        case WM_SETFOCUS: focus_page(); return 0;
        case WM_DISPLAYCHANGE:
            tell_displays();
            if (fullscreen) place_fullscreen();
            return 0;
        case WM_DPICHANGED: {
            const auto& r = *reinterpret_cast<const RECT*>(lp);
            if (fullscreen) place_fullscreen();
            else SetWindowPos(hwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_NOZORDER);
            return 0;
        }
        case WM_SYSCOMMAND:
            if ((wp & 0xFFF0) == SC_KEYMENU && lp != VK_SPACE) return 0; // Alt alone must not freeze the page
            break;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        default: break;
        }
        return DefWindowProcW(hwnd, message, wp, lp);
    }

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp)
    {
        if (message == WM_NCCREATE) {
            auto* self = static_cast<Impl*>(reinterpret_cast<const CREATESTRUCTW*>(lp)->lpCreateParams);
            self->hwnd = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        return self ? self->handle(message, wp, lp) : DefWindowProcW(window, message, wp, lp);
    }

    void run()
    {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        try {
            const auto instance = GetModuleHandleW(nullptr);
            WNDCLASSW cls{};
            cls.lpfnWndProc = procedure;
            cls.hInstance = instance;
            cls.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
            cls.hIcon = LoadIconW(instance, L"IDI_AIMVAL");
            cls.hbrBackground = CreateSolidBrush(RGB(0x0f, 0x19, 0x23));
            cls.lpszClassName = kClass;
            RegisterClassW(&cls);
            const int w = GetSystemMetrics(SM_CXSCREEN) * 4 / 5, h = GetSystemMetrics(SM_CYSCREEN) * 4 / 5;
            const DWORD ex = options.offscreen ? WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW : WS_EX_APPWINDOW;
            if (!CreateWindowExW(ex, kClass, L"openVaim", options.offscreen ? WS_POPUP | WS_CLIPCHILDREN : WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                 options.offscreen ? -20000 : w / 8, options.offscreen ? -20000 : h / 8,
                                 options.offscreen ? 1920 : w, options.offscreen ? 1080 : h, nullptr, nullptr, instance, this)) {
                throw std::runtime_error("Cannot create the menu window");
            }
            start_core();
            tell_displays();
            tell_state();
            {
                std::scoped_lock lock(mutex);
                started = true;
                changed.notify_all();
            }
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            // The window only closes once aim-core is gone; a read still waiting then would never end by itself.
            while (WaitForSingleObject(reader.native_handle(), 20) == WAIT_TIMEOUT) CancelSynchronousIo(reader.native_handle());
            reader.join();
            watcher.join();
            if (runtime.joinable()) runtime.detach(); // only while Microsoft's setup still runs
            if (relaunch) start_again();
        } catch (const std::exception& error) {
            std::scoped_lock lock(mutex);
            failure = error.what();
            started = start_failed = no_engine = true;
            changed.notify_all();
        }
        close_view();
        if (SUCCEEDED(com)) CoUninitialize();
    }
};

WebHost::WebHost(WebHostOptions options) : impl_(std::make_unique<Impl>())
{
    impl_->options = std::move(options);
    impl_->thread = std::thread([impl = impl_.get()] { impl->run(); });
    std::unique_lock lock(impl_->mutex);
    impl_->changed.wait(lock, [&] { return impl_->started; });
    if (impl_->start_failed) {
        const auto why = impl_->failure;
        lock.unlock();
        impl_->thread.join();
        throw std::runtime_error(why);
    }
}

WebHost::~WebHost() { finish(); }

std::optional<WebEngineStart> WebHost::wait_engine()
{
    std::unique_lock lock(impl_->mutex);
    impl_->changed.wait(lock, [&] { return impl_->engine || impl_->no_engine; });
    return impl_->engine;
}

HWND WebHost::window() const noexcept { return impl_->hwnd; }

void WebHost::round_visible(bool visible) noexcept { PostMessageW(impl_->hwnd, WM_ROUND, visible ? 1 : 0, 0); }

void WebHost::engine_failed(const std::string& why)
{
    {
        std::scoped_lock lock(impl_->mutex);
        impl_->failure = why;
    }
    PostMessageW(impl_->hwnd, WM_ENGINE_FAILED, 0, 0);
    // Until aim-core ends (the player closes the game).
    WaitForSingleObject(impl_->process.value, INFINITE);
}

void WebHost::finish()
{
    if (!impl_->thread.joinable()) return;
    PostMessageW(impl_->hwnd, WM_FINISH, 0, 0);
    impl_->thread.join();
}

}

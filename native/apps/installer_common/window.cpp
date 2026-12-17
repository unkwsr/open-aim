#include "distribution.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include "theme.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

namespace av::installer {
namespace {
constexpr UINT refresh = WM_APP + 1;
constexpr UINT complete = WM_APP + 2;
enum Id { channel = 101, primary, repair, folder, key, desktop, notes, version, status, dev_check };

struct Result {
    std::wstring error;
    bool restart{};
    bool dev_access_denied{};
};

struct Update {
    std::wstring text;
    int percent;
};

std::wstring value(HWND control) {
    std::wstring result(GetWindowTextLengthW(control) + 1, L'\0');
    result.resize(GetWindowTextW(control, result.data(), static_cast<int>(result.size())));
    return result;
}

void fill(HDC dc, const RECT& rect, COLORREF color) {
    const auto brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

std::wstring trim_whitespace(std::wstring_view text) {
    const auto first = text.find_first_not_of(L" \t\r\n");
    if (first == text.npos) return {};
    const auto last = text.find_last_not_of(L" \t\r\n");
    return std::wstring(text.substr(first, last - first + 1));
}

struct PromptState {
    HWND hwnd{};
    HWND edit{};
    HWND ok{};
    HFONT body{};
    HBRUSH raised{CreateSolidBrush(theme::raised)};
    HBRUSH background{CreateSolidBrush(theme::background)};
    UINT dpi{96};
    std::wstring code;
    bool done{};

    ~PromptState() {
        if (body) DeleteObject(body);
        DeleteObject(raised);
        DeleteObject(background);
    }

    int px(int number) const { return MulDiv(number, dpi, 96); }
};

LRESULT CALLBACK prompt_edit_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR,
                                  DWORD_PTR state) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        SendMessageW(GetParent(hwnd), WM_COMMAND, MAKEWPARAM(IDOK, BN_CLICKED), 0);
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
        SendMessageW(GetParent(hwnd), WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), 0);
        return 0;
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == L'\n')) return 0;
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        InvalidateRect(GetParent(hwnd), nullptr, FALSE);
    }
    (void)state;
    return DefSubclassProc(hwnd, msg, wp, lp);
}

LRESULT CALLBACK prompt_button_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR,
                                    DWORD_PTR) {
    if (msg == WM_MOUSEMOVE) {
        TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, hwnd};
        TrackMouseEvent(&tracking);
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (msg == WM_MOUSELEAVE) {
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        InvalidateRect(hwnd, nullptr, FALSE);
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

LRESULT CALLBACK prompt_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* state = static_cast<PromptState*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        state->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    auto* state = reinterpret_cast<PromptState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!state) return DefWindowProcW(hwnd, msg, wp, lp);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(hwnd, &paint);
        RECT rect{};
        GetClientRect(hwnd, &rect);
        fill(dc, rect, theme::background);
        fill(dc, {0, 0, rect.right, state->px(3)}, theme::accent);
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, state->body);
        SetTextColor(dc, theme::muted);
        const wchar_t* label = L"Dev access code";
        TextOutW(dc, state->px(20), state->px(18), label, lstrlenW(label));
        const RECT box{state->px(20), state->px(44), state->px(340), state->px(82)};
        fill(dc, box, GetFocus() == state->edit ? theme::accent_hover : theme::border);
        fill(dc, {box.left + 1, box.top + 1, box.right - 1, box.bottom - 1}, theme::raised);
        EndPaint(hwnd, &paint);
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        const auto dc = reinterpret_cast<HDC>(wp);
        SetBkColor(dc, theme::raised);
        SetTextColor(dc, theme::text);
        return reinterpret_cast<LRESULT>(state->raised);
    }
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        auto rect = item.rcItem;
        const auto dc = item.hDC;
        const bool focused = (item.itemState & ODS_FOCUS) != 0;
        const bool pressed = (item.itemState & ODS_SELECTED) != 0;
        POINT cursor{};
        bool hovered = false;
        if (GetCursorPos(&cursor)) {
            ScreenToClient(item.hwndItem, &cursor);
            hovered = PtInRect(&rect, cursor) != 0;
        }
        const auto color = pressed ? theme::pressed : hovered ? theme::accent_hover : theme::accent;
        fill(dc, rect, focused ? theme::accent_hover : theme::border);
        InflateRect(&rect, -1, -1);
        fill(dc, rect, color);
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, state->body);
        SetTextColor(dc, pressed ? theme::text : theme::background);
        const auto caption = value(item.hwndItem);
        DrawTextW(dc, caption.c_str(), -1, &rect, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_CENTER);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            const auto entered = trim_whitespace(value(state->edit));
            if (entered.empty()) {
                SetFocus(state->edit);
                return 0;
            }
            state->code = entered;
            state->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        if (LOWORD(wp) == IDCANCEL) {
            state->code.clear();
            state->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_CLOSE:
        state->code.clear();
        state->done = true;
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

std::wstring prompt_dev_access_code(HWND parent, UINT dpi) {
    const auto instance = GetModuleHandleW(nullptr);
    constexpr wchar_t class_name[] = L"AimValDevAccessPrompt";
    WNDCLASSW wc{};
    if (!GetClassInfoW(instance, class_name, &wc)) {
        wc.hInstance = instance;
        wc.lpszClassName = class_name;
        wc.lpfnWndProc = prompt_proc;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        if (!RegisterClassW(&wc)) return {};
    }
    PromptState state;
    state.dpi = dpi;
    constexpr DWORD flags = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    RECT rect{0, 0, state.px(360), state.px(146)};
    AdjustWindowRectExForDpi(&rect, flags, FALSE, 0, dpi);
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    RECT parent_rect{};
    GetWindowRect(parent, &parent_rect);
    const int x = parent_rect.left + ((parent_rect.right - parent_rect.left) - width) / 2;
    const int y = parent_rect.top + ((parent_rect.bottom - parent_rect.top) - height) / 2;
    const auto hwnd = CreateWindowExW(0, class_name, L"Dev access code", flags,
        x, y, width, height, parent, nullptr, instance, &state);
    if (!hwnd) return {};
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
    state.body = CreateFontW(-state.px(theme::body), 0, 0, 0, FW_NORMAL, 0, 0, 0,
                             DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, theme::face);
    state.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(201)), instance, nullptr);
    state.ok = CreateWindowExW(0, L"BUTTON", L"OK",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | BS_DEFPUSHBUTTON,
        0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDOK)), instance, nullptr);
    SendMessageW(state.edit, WM_SETFONT, WPARAM(state.body), 1);
    SendMessageW(state.ok, WM_SETFONT, WPARAM(state.body), 1);
    const auto dc = GetDC(hwnd);
    const auto previous = SelectObject(dc, state.body);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, previous);
    ReleaseDC(hwnd, dc);
    const int inset = (state.px(38) - metrics.tmHeight) / 2;
    MoveWindow(state.edit, state.px(31), state.px(44) + inset, state.px(298), metrics.tmHeight, TRUE);
    MoveWindow(state.ok, state.px(244), state.px(96), state.px(96), state.px(34), TRUE);
    SetWindowSubclass(state.edit, prompt_edit_proc, 1, reinterpret_cast<DWORD_PTR>(&state));
    SetWindowSubclass(state.ok, prompt_button_proc, 1, reinterpret_cast<DWORD_PTR>(&state));
    EnableWindow(parent, FALSE);
    ShowWindow(hwnd, SW_SHOW);
    SetFocus(state.edit);
    MSG message{};
    while (!state.done && GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);
    return state.code;
}

struct Window {
    Options options;
    bool setup;
    std::string_view verification_key;
    HWND hwnd{};
    HWND controls[dev_check - channel + 1]{};
    HFONT body{}, heading{};
    HBRUSH panel{CreateSolidBrush(theme::panel)};
    HBRUSH raised{CreateSolidBrush(theme::raised)};
    HBRUSH background{CreateSolidBrush(theme::background)};
    UINT dpi{96};
    int percent{-1};
    bool busy{};
    bool waiting{};
    bool closing{};
    bool playable{};
    bool reopen{};
    UpdateControl update_control;
    bool error{};
    bool pending_join{};
    bool shortcut{true};
    std::thread worker;

    ~Window() {
        if (worker.joinable()) worker.join();
        if (body) DeleteObject(body);
        if (heading) DeleteObject(heading);
        DeleteObject(panel);
        DeleteObject(raised);
        DeleteObject(background);
    }

    HWND control(Id id) const { return controls[id - channel]; }
    int px(int number) const { return MulDiv(number, dpi, 96); }
    static constexpr int label_to_panel = 23;
    static constexpr int folder_top = 78 + label_to_panel;
    static constexpr int key_top = 144 + label_to_panel;
    static constexpr int field_height = 38;

    void add(Id id, PCWSTR kind, PCWSTR caption, DWORD style) {
        controls[id - channel] = CreateWindowExW(0, kind, caption, WS_CHILD | WS_VISIBLE | style,
            0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
            GetModuleHandleW(nullptr), nullptr);
    }

    void place(Id id, int x, int y, int width, int height) const {
        MoveWindow(control(id), px(x), px(y), px(width), px(height), TRUE);
    }

    void layout() {
        const auto previous_body = body;
        const auto previous_heading = heading;
        body = CreateFontW(-px(theme::body), 0, 0, 0, FW_NORMAL, 0, 0, 0,
                           DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, theme::face);
        heading = CreateFontW(-px(theme::heading), 0, 0, 0, FW_BOLD, 0, 0, 0,
                              DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, theme::face);
        for (const auto item : controls) if (item) SendMessageW(item, WM_SETFONT, WPARAM(body), 1);
        if (previous_body) DeleteObject(previous_body);
        if (previous_heading) DeleteObject(previous_heading);
        SendMessageW(control(channel), CB_SETITEMHEIGHT, -1, px(28));
        SendMessageW(control(channel), CB_SETITEMHEIGHT, 0, px(28));
        place(channel, 388, 28, 118, 114);
        if (setup) {
            const auto dc = GetDC(hwnd);
            const auto previous = SelectObject(dc, body);
            TEXTMETRICW metrics{};
            GetTextMetricsW(dc, &metrics);
            SelectObject(dc, previous);
            ReleaseDC(hwnd, dc);
            const int inset = (px(field_height) - metrics.tmHeight) / 2;
            for (const auto id : {folder, key}) {
                const int top = id == folder ? folder_top : key_top;
                MoveWindow(control(id), px(35), px(top) + inset, px(460), metrics.tmHeight, TRUE);
            }
            place(desktop, 24, 211, 156, 34);
            place(primary, 374, 270, 132, 38);
        } else {
            place(version, 230, 102, 276, 20);
            place(notes, 34, 134, 460, 109);
            place(dev_check, 24, 270, 218, 38);
            place(repair, 254, 270, 108, 38);
            place(primary, 374, 270, 132, 38);
        }
        InvalidateRect(hwnd, nullptr, TRUE);
    }

    void display() {
        const auto state = installed(options);
        if (!setup) {
            ShowWindow(control(dev_check), options.channel == "dev" ?
                SW_SHOWNOACTIVATE : SW_HIDE);
            auto shown = state.version;
            auto message_text = state.notes;
            if (options.notes_requested) {
                if (!options.updates.empty()) shown = options.updates;
                message_text = saved_notes(options, options.updates);
                if (!options.updates.empty() && message_text.empty()) {
                    message_text = "No patch notes are saved for version " + shown + ".";
                }
            }
            SetWindowTextW(control(version), shown.empty() ? L"No installed version" :
                           (L"Version " + wide(shown)).c_str());
            auto message = wide(message_text);
            for (size_t next = 0; (next = message.find(L'\n', next)) != message.npos; next += 2) {
                if (next == 0 || message[next - 1] != L'\r') message.insert(next, 1, L'\r');
            }
            SetWindowTextW(control(notes), message.c_str());
        }
        playable = !state.slot.empty();
        if (setup) EnableWindow(control(primary), !busy || waiting);
        else enable_play();
    }

    void enable_play() const {
        EnableWindow(control(primary), playable && !(busy && update_control.shared_import));
    }

    // Starts the game for the invite stored in options and clears it on success. Returns the
    // error text so the caller can show it without losing its own status update.
    std::wstring play_invite() {
        if (options.invite.empty()) return {};
        try {
            play(options);
            options.invite.clear();
            return {};
        } catch (const std::exception& problem) {
            return wide(problem.what());
        }
    }

    void play_current() {
        try {
            if (options.invite.empty()) play(options);
            else {
                if (const auto problem = play_invite(); !problem.empty()) {
                    throw std::runtime_error(utf8(problem));
                }
            }
            options.play = false;
            pending_join = false;
        } catch (const std::exception& problem) {
            error = true;
            SetWindowTextW(control(status), wide(problem.what()).c_str());
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    }

    void receive_request() {
        if (setup) return;
        std::vector<std::filesystem::path> requests;
        std::error_code error;
        for (std::filesystem::directory_iterator it(options.root, error), end;
             !error && it != end; it.increment(error)) {
            if (!it->is_regular_file()) continue;
            const auto name = it->path().filename().wstring();
            if (name.starts_with(L".request-") && it->path().extension() == L".txt") {
                requests.push_back(it->path());
            }
        }
        std::ranges::sort(requests);
        bool found = false;
        bool joined = false;
        for (const auto& path : requests) {
            try {
                std::ifstream input(path, std::ios::binary);
                const std::string text{std::istreambuf_iterator<char>(input),
                                       std::istreambuf_iterator<char>()};
                bool request_join = false;
                if (apply_launcher_request(text, options, &request_join)) {
                    found = true;
                    joined = joined || request_join;
                }
            } catch (const std::exception&) {
                // Discard an unreadable request rather than retrying it forever.
            }
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
        std::error_code ignored;
        std::filesystem::remove(options.root / L".request.txt", ignored);
        if (found) display();
        if (!options.test) {
            ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
        }
        if (joined) {
            if (busy) pending_join = true;
            else play_current();
        }
    }

    void init() {
        add(channel, L"COMBOBOX", L"Channel",
            WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS);
        SendMessageW(control(channel), CB_ADDSTRING, 0, LPARAM(L"Live"));
        SendMessageW(control(channel), CB_ADDSTRING, 0, LPARAM(L"Dev"));
        SendMessageW(control(channel), CB_SETCURSEL, options.channel == "dev", 0);
        if (setup) {
            add(folder, L"EDIT", options.root.c_str(), WS_TABSTOP | ES_AUTOHSCROLL);
            add(key, L"EDIT", options.key.c_str(), WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD);
            add(desktop, L"BUTTON", L"Desktop shortcut", WS_TABSTOP | BS_OWNERDRAW);
        } else {
            add(version, L"STATIC", L"", SS_RIGHT);
            add(notes, L"EDIT", L"", WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL);
            add(repair, L"BUTTON", L"Repair", WS_TABSTOP | BS_OWNERDRAW);
            add(dev_check, L"BUTTON", L"Check for updates on Play", WS_TABSTOP | BS_AUTOCHECKBOX);
            SendMessageW(control(dev_check), BM_SETCHECK,
                std::filesystem::exists(options.root / L".skip-dev-play-check") ?
                    BST_UNCHECKED : BST_CHECKED, 0);
        }
        add(primary, L"BUTTON", setup ? L"Install" : L"Play", WS_TABSTOP | BS_OWNERDRAW);
        add(status, L"STATIC", L"", SS_NOPREFIX);
        ShowWindow(control(status), SW_HIDE);
        layout();
        display();
    }

    void start(bool fix, bool play_after = false) {
        if (busy) return;
        options.channel = SendMessageW(control(channel), CB_GETCURSEL, 0, 0) == 1 ? "dev" : "live";
        options.repair = fix;
        options.play = play_after;
        if (setup && !options.test) {
            const auto path = value(control(folder));
            if (path.empty() || !std::filesystem::path(path).is_absolute()) {
                SetWindowTextW(control(status), L"Enter an absolute path for the install folder.");
                return;
            }
            options.root = std::filesystem::path(path).lexically_normal();
            options.key = value(control(key));
            options.desktop = shortcut;
        }
        if (options.channel == "dev" && options.dev_access.empty() && !options.test) {
            const auto code = prompt_dev_access_code(hwnd, dpi);
            if (code.empty()) {
                SendMessageW(control(channel), CB_SETCURSEL, 0, 0);
                options.channel = "live";
                if (const auto item = control(dev_check)) ShowWindow(item, SW_HIDE);
                return;
            }
            options.dev_access = code;
            try {
                save_dev_access_code(options.root, code);
            } catch (const std::exception& problem) {
                error = true;
                SetWindowTextW(control(status), wide(problem.what()).c_str());
                InvalidateRect(hwnd, nullptr, FALSE);
                return;
            }
        }
        if (worker.joinable()) worker.join();
        busy = true;
        pending_join = !options.invite.empty();
        update_control.override_wait = false;
        update_control.cancelled = false;
        update_control.waiting = false;
        update_control.coexistence_watch = options.coexistence_watch;
        error = false;
        percent = -1;
        ShowWindow(control(dev_check), !setup && options.channel == "dev" ?
            SW_SHOWNOACTIVATE : SW_HIDE);
        if (setup) EnableWindow(control(primary), FALSE);
        for (const auto id : {repair, channel, folder, key, desktop, dev_check}) {
            if (const auto item = control(id)) EnableWindow(item, FALSE);
        }
        SetWindowTextW(control(status), L"Checking for updates");
        SetTimer(hwnd, 1, 90, nullptr);
        worker = std::thread([this, update_options = options] {
            auto result = std::make_unique<Result>();
            try {
                result->restart = apply_release(update_options, [&](std::wstring text, int amount) {
                    auto update = std::make_unique<Update>(std::move(text), amount);
                    if (PostMessageW(hwnd, refresh, 0, LPARAM(update.get()))) update.release();
                }, &update_control, verification_key);
            } catch (const DevAccessDeniedError& problem) {
                result->dev_access_denied = true;
                result->error = wide(problem.what());
            } catch (const std::exception& problem) {
                result->error = wide(problem.what());
            }
            if (PostMessageW(hwnd, complete, 0, LPARAM(result.get()))) result.release();
        });
    }

    void show_waiting(bool value) {
        if (waiting == value) return;
        waiting = value;
        const auto action = control(setup ? primary : repair);
        SetWindowTextW(action, waiting ? L"Update now" : setup ? L"Install" : L"Repair");
        EnableWindow(action, waiting || !busy);
    }

    void done(Result& result) {
        worker.join();
        busy = false;
        if (closing) {
            DestroyWindow(hwnd);
            return;
        }
        show_waiting(false);
        KillTimer(hwnd, 1);
        if (result.error.empty()) {
            try {
                if (setup) finish_setup(options);
                if ((setup || result.restart) && options.capture.empty()) {
                    reopen = true;
                    DestroyWindow(hwnd);
                    return;
                }
            } catch (const std::exception& problem) {
                result.error = wide(problem.what());
            }
        }
        if (result.dev_access_denied) {
            options.dev_access.clear();
            options.channel = "live";
            SendMessageW(control(channel), CB_SETCURSEL, 0, 0);
            if (const auto item = control(dev_check)) ShowWindow(item, SW_HIDE);
        }
        if (!setup && !result.dev_access_denied && (pending_join || options.play)) {
            try {
                if (!options.invite.empty()) {
                    const auto problem = play_invite();
                    if (result.error.empty()) result.error = problem;
                } else if (result.error.empty() || playable) {
                    play(options);
                }
            } catch (const std::exception& problem) {
                if (result.error.empty()) result.error = wide(problem.what());
            }
        }
        pending_join = false;
        options.play = false;
        error = !result.error.empty();
        SetWindowTextW(control(status), result.error.c_str());
        for (const auto id : {repair, channel, folder, key, desktop, dev_check}) {
            if (const auto item = control(id)) EnableWindow(item, TRUE);
        }
        display();
        InvalidateRect(hwnd, nullptr, TRUE);
    }

    void paint(HDC dc) const {
        RECT rect{};
        GetClientRect(hwnd, &rect);
        fill(dc, rect, theme::background);
        fill(dc, {0, 0, rect.right, px(3)}, theme::accent);
        SetBkMode(dc, TRANSPARENT);
        const auto label = [&](int x, int y, PCWSTR text, COLORREF color) {
            SetTextColor(dc, color);
            TextOutW(dc, px(x), px(y), text, lstrlenW(text));
        };
        SelectObject(dc, heading);
        label(24, 24, setup ? L"AimVal Setup" : L"AimVal", theme::text);
        SelectObject(dc, body);
        if (setup) {
            label(24, 78, L"Install folder", theme::muted);
            label(24, 144, L"Access key", theme::muted);
            for (const auto top : {folder_top, key_top}) {
                const auto item = control(top == folder_top ? folder : key);
                fill(dc, {px(24), px(top), px(506), px(top + field_height)},
                     GetFocus() == item ? theme::accent_hover : theme::border);
                fill(dc, {px(25), px(top + 1), px(505), px(top + field_height - 1)}, theme::raised);
            }
        } else {
            label(24, 102, L"Patch notes", theme::muted);
            fill(dc, {px(24), px(102 + label_to_panel), px(506), px(252)}, theme::panel);
        }
        if (busy && !waiting) {
            fill(dc, {px(24), px(316), px(506), px(320)}, theme::border);
            const int left = percent < 0 ? (GetTickCount64() / 8) % 385 : 0;
            const int width = percent < 0 ? 96 : 482 * std::clamp(percent, 0, 100) / 100;
            fill(dc, {px(24 + left), px(316), px(24 + left + width), px(320)}, theme::accent);
        }
        const auto message = waiting ? std::wstring(update_wait_message) :
            update_control.waiting_for_aimval ? std::wstring(aimval_wait_message) :
            !setup && update_control.shared_import ? std::wstring(import_wait_message) :
            value(control(status));
        if (!message.empty()) {
            RECT line{px(24), px(327), px(506), px(372)};
            SetTextColor(dc, error ? theme::accent_hover : theme::text);
            DrawTextW(dc, message.c_str(), -1, &line, DT_WORDBREAK | DT_NOPREFIX);
        }
    }

    void draw(const DRAWITEMSTRUCT& item) const {
        auto rect = item.rcItem;
        const auto dc = item.hDC;
        const bool focused = (item.itemState & ODS_FOCUS) != 0;
        const bool disabled = !IsWindowEnabled(item.hwndItem);
        bool hovered = (item.itemState & ODS_HOTLIGHT) != 0;
        if (item.CtlType == ODT_BUTTON) {
            POINT cursor{};
            if (GetCursorPos(&cursor)) {
                ScreenToClient(item.hwndItem, &cursor);
                hovered = PtInRect(&rect, cursor) && WindowFromPoint([&] {
                    auto screen = cursor;
                    ClientToScreen(item.hwndItem, &screen);
                    return screen;
                }()) == item.hwndItem;
            }
        }
        const bool pressed = (item.itemState & ODS_SELECTED) != 0;
        const bool accent = item.CtlID == primary && !disabled;
        const auto color = disabled ? theme::panel : accent ?
            (pressed ? theme::pressed : hovered ? theme::accent_hover : theme::accent) :
            (pressed ? theme::border : hovered ? theme::hover : theme::raised);
        if (item.CtlID == desktop) {
            fill(dc, rect, theme::background);
        } else {
            fill(dc, rect, focused ? theme::accent_hover : theme::border);
            InflateRect(&rect, -1, -1);
            fill(dc, rect, color);
        }
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, body);
        SetTextColor(dc, disabled ? theme::muted :
                     accent && !pressed ? theme::background : theme::text);
        std::wstring caption;
        if (item.CtlID == channel) {
            caption = item.itemID == 1 ? L"Dev" : L"Live";
        } else if (item.CtlID == desktop) {
            caption = L"Desktop shortcut";
            const int top = (rect.bottom - rect.top - px(15)) / 2;
            RECT check{rect.left, rect.top + top, rect.left + px(15), rect.top + top + px(15)};
            fill(dc, check, focused || hovered ? theme::accent_hover :
                 shortcut && !disabled ? theme::accent : theme::border);
            InflateRect(&check, -1, -1);
            if (!shortcut) fill(dc, check, color);
            if (shortcut) {
                const auto pen = CreatePen(PS_SOLID, px(2), theme::background);
                const auto old = SelectObject(dc, pen);
                MoveToEx(dc, check.left + px(2), check.top + px(6), nullptr);
                LineTo(dc, check.left + px(5), check.top + px(9));
                LineTo(dc, check.left + px(11), check.top + px(3));
                SelectObject(dc, old);
                DeleteObject(pen);
            }
            rect.left += px(15);
        } else {
            caption = value(item.hwndItem);
        }
        rect.left += px(10);
        rect.right -= px(10);
        DrawTextW(dc, caption.c_str(), -1, &rect,
                  DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX |
                  (item.CtlID == channel || item.CtlID == desktop ? DT_LEFT : DT_CENTER));
    }

    void draw_channel(HWND item, HDC dc) const {
        RECT rect{};
        GetClientRect(item, &rect);
        const bool enabled = IsWindowEnabled(item);
        POINT cursor{};
        GetCursorPos(&cursor);
        ScreenToClient(item, &cursor);
        const bool hover = PtInRect(&rect, cursor);
        const bool open = SendMessageW(item, CB_GETDROPPEDSTATE, 0, 0) != 0;
        fill(dc, rect, GetFocus() == item ? theme::accent_hover : theme::border);
        InflateRect(&rect, -1, -1);
        fill(dc, rect, !enabled ? theme::panel :
             open ? theme::border : hover ? theme::hover : theme::raised);
        const auto ink = enabled ? theme::text : theme::muted;
        SetTextColor(dc, ink);
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, body);
        rect.left += px(12);
        const bool dev = SendMessageW(item, CB_GETCURSEL, 0, 0) == 1;
        DrawTextW(dc, dev ? L"Dev" : L"Live", -1, &rect, DT_SINGLELINE | DT_VCENTER);
        const auto pen = CreatePen(PS_SOLID, px(1), ink);
        const auto old = SelectObject(dc, pen);
        const auto x = rect.right - px(16);
        const auto y = (rect.top + rect.bottom) / 2;
        MoveToEx(dc, x - px(4), y - px(2), nullptr);
        LineTo(dc, x, y + px(2));
        LineTo(dc, x + px(5), y - px(3));
        SelectObject(dc, old);
        DeleteObject(pen);
    }

    void print_client(HDC dc) const {
        paint(dc);
        for (const auto item : controls) {
            if (!item || !IsWindowVisible(item)) continue;
            RECT rect{};
            GetWindowRect(item, &rect);
            MapWindowPoints(nullptr, hwnd, reinterpret_cast<POINT*>(&rect), 2);
            const auto saved = SaveDC(dc);
            IntersectClipRect(dc, rect.left, rect.top, rect.right, rect.bottom);
            OffsetViewportOrgEx(dc, rect.left, rect.top, nullptr);
            if (item == control(channel)) draw_channel(item, dc);
            else SendMessageW(item, WM_PRINT, WPARAM(dc), PRF_CLIENT | PRF_ERASEBKGND);
            RestoreDC(dc, saved);
        }
    }
};

LRESULT CALLBACK child(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR state) {
    auto& window = *reinterpret_cast<Window*>(state);
    if (hwnd == window.control(channel)) {
        if (msg == WM_PAINT) {
            PAINTSTRUCT paint{};
            window.draw_channel(hwnd, BeginPaint(hwnd, &paint));
            EndPaint(hwnd, &paint);
            return 0;
        }
        if (msg == WM_PRINTCLIENT) {
            window.draw_channel(hwnd, reinterpret_cast<HDC>(wp));
            return 0;
        }
        if (msg == WM_NCPAINT) return 0;
    }
    if (msg == WM_MOUSEMOVE) {
        TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, hwnd};
        TrackMouseEvent(&tracking);
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (msg == WM_MOUSELEAVE) {
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        InvalidateRect(GetParent(hwnd), nullptr, FALSE);
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

LRESULT CALLBACK dispatch(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* window = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        window->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(window));
    }
    auto* window = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!window) return DefWindowProcW(hwnd, msg, wp, lp);
    if (msg == RegisterWindowMessageW(L"AimValLauncherRequest")) {
        window->receive_request();
        return 0;
    }
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const auto dc = BeginPaint(hwnd, &paint);
        RECT rect{};
        GetClientRect(hwnd, &rect);
        const auto buffer = CreateCompatibleDC(dc);
        const auto bitmap = CreateCompatibleBitmap(dc, rect.right, rect.bottom);
        if (buffer && bitmap) {
            const auto old = SelectObject(buffer, bitmap);
            window->paint(buffer);
            BitBlt(dc, 0, 0, rect.right, rect.bottom, buffer, 0, 0, SRCCOPY);
            SelectObject(buffer, old);
        } else {
            window->paint(dc);
        }
        if (bitmap) DeleteObject(bitmap);
        if (buffer) DeleteDC(buffer);
        EndPaint(hwnd, &paint);
        return 0;
    }
    case WM_PRINTCLIENT:
        window->paint(reinterpret_cast<HDC>(wp));
        return 0;
    case WM_PRINT:
        if ((lp & (PRF_CLIENT | PRF_NONCLIENT)) == PRF_CLIENT) {
            window->print_client(reinterpret_cast<HDC>(wp));
            return 0;
        }
        break;
    case WM_DRAWITEM:
        window->draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));
        return TRUE;
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
        const auto dc = reinterpret_cast<HDC>(wp);
        const auto item = reinterpret_cast<HWND>(lp);
        const bool edit = item == window->control(folder) || item == window->control(key);
        const bool boxed = edit || item == window->control(notes);
        const auto background = edit ? theme::raised : boxed ? theme::panel : theme::background;
        SetBkColor(dc, background);
        SetTextColor(dc, item == window->control(status) && window->error ?
                     theme::accent_hover : theme::text);
        if (boxed) return reinterpret_cast<LRESULT>(edit ? window->raised : window->panel);
        return reinterpret_cast<LRESULT>(window->background);
    }
    case WM_COMMAND:
        if (LOWORD(wp) == channel && HIWORD(wp) == CBN_SELCHANGE && !window->setup) {
            window->start(false);
        } else if (window->waiting && LOWORD(wp) == (window->setup ? primary : repair)) {
            window->update_control.override_wait = true;
            window->show_waiting(false);
        } else if (LOWORD(wp) == repair && !window->busy) {
            window->start(true);
        } else if (LOWORD(wp) == desktop) {
            window->shortcut = !window->shortcut;
            InvalidateRect(window->control(desktop), nullptr, FALSE);
        } else if (LOWORD(wp) == dev_check && HIWORD(wp) == BN_CLICKED && !window->busy) {
            const auto item = window->control(dev_check);
            const auto checked = SendMessageW(item, BM_GETCHECK, 0, 0) == BST_CHECKED;
            const auto marker = window->options.root / L".skip-dev-play-check";
            std::error_code failure;
            if (checked) std::filesystem::remove(marker, failure);
            else {
                std::ofstream output(marker);
                output.close();
                if (!output) failure = std::make_error_code(std::errc::io_error);
            }
            if (failure) {
                SendMessageW(item, BM_SETCHECK, checked ? BST_UNCHECKED : BST_CHECKED, 0);
                window->error = true;
                SetWindowTextW(window->control(status), L"Could not save the Dev update setting.");
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        } else if (LOWORD(wp) == primary) {
            if (window->setup) {
                if (!window->busy) window->start(false);
            } else if (!window->busy && window->options.channel == "dev" &&
                     SendMessageW(window->control(dev_check), BM_GETCHECK, 0, 0) == BST_CHECKED) {
                window->start(false, true);
            }
            else if (window->playable && !window->update_control.shared_import) {
                window->play_current();
            }
        }
        return 0;
    case WM_DPICHANGED: {
        window->dpi = HIWORD(wp);
        const auto rect = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd, nullptr, rect->left, rect->top, rect->right - rect->left,
                     rect->bottom - rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
        window->layout();
        return 0;
    }
    case refresh: {
        const std::unique_ptr<Update> update(reinterpret_cast<Update*>(lp));
        window->percent = update->percent;
        SetWindowTextW(window->control(status), update->text.c_str());
        return 0;
    }
    case complete: {
        const std::unique_ptr<Result> result(reinterpret_cast<Result*>(lp));
        window->done(*result);
        return 0;
    }
    case WM_TIMER:
        window->show_waiting(window->update_control.waiting && !window->update_control.override_wait);
        if (!window->setup) window->enable_play();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_CLOSE:
        if (window->busy) {
            window->closing = true;
            window->update_control.cancelled = true;
            return 0;
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

BOOL CALLBACK secondary(HMONITOR monitor, HDC, LPRECT, LPARAM output) {
    MONITORINFO info{sizeof(MONITORINFO)};
    GetMonitorInfoW(monitor, &info);
    if ((info.dwFlags & MONITORINFOF_PRIMARY) == 0) {
        *reinterpret_cast<RECT*>(output) = info.rcWork;
        return FALSE;
    }
    return TRUE;
}
}

bool run_window(Options& options, bool setup, std::string_view verification_key) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Window window{std::move(options), setup, verification_key};
    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW style{};
    style.hInstance = instance;
    style.lpszClassName = setup ? L"AimValDistributionSetup" : L"AimValDistribution";
    style.lpfnWndProc = dispatch;
    style.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&style)) throw std::runtime_error("Could not register the AimVal window.");
    RECT area{};
    const bool hidden = window.options.test && window.options.capture == L"hidden";
    if (window.options.test && !hidden) {
        EnumDisplayMonitors(nullptr, nullptr, secondary, reinterpret_cast<LPARAM>(&area));
        if (IsRectEmpty(&area)) throw std::runtime_error("Secondary display is unavailable.");
    }
    constexpr DWORD flags = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX |
                            WS_CLIPCHILDREN;
    const auto hwnd = CreateWindowExW(window.options.test ? WS_EX_NOACTIVATE : 0,
        style.lpszClassName, setup ? L"AimVal Setup" : L"AimVal", flags,
        window.options.test ? area.left + 36 : CW_USEDEFAULT,
        window.options.test ? area.top + 36 : CW_USEDEFAULT, 560, 405,
        nullptr, nullptr, instance, &window);
    if (!hwnd) throw std::runtime_error("Could not open the AimVal window.");
    for (const bool tiny : {true, false}) {
        const int cx = GetSystemMetricsForDpi(tiny ? SM_CXSMICON : SM_CXICON, GetDpiForWindow(hwnd));
        const auto icon = LoadImageW(instance, L"IDI_AIMVAL", IMAGE_ICON, cx, cx, LR_DEFAULTCOLOR);
        if (icon) SendMessageW(hwnd, WM_SETICON, tiny ? ICON_SMALL : ICON_BIG, reinterpret_cast<LPARAM>(icon));
    }
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
    window.dpi = GetDpiForWindow(hwnd);
    RECT size{0, 0, window.px(530), window.px(378)};
    AdjustWindowRectExForDpi(&size, flags, FALSE, 0, window.dpi);
    SetWindowPos(hwnd, nullptr, 0, 0, size.right - size.left, size.bottom - size.top,
                 SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
    window.init();
    for (const auto item : window.controls) {
        if (item) SetWindowSubclass(item, child, 1, reinterpret_cast<DWORD_PTR>(&window));
    }
    if (!hidden) ShowWindow(hwnd, window.options.test ? SW_SHOWNOACTIVATE : SW_SHOW);
    // A notes-only protocol launch shows saved notes and must not check for, install or
    // restart an update. Channel changes and Repair still call start() explicitly.
    const bool notes_only = notes_only_launch(window.options, setup);
    if (!notes_only &&
        ((!setup && window.options.capture != L"idle") ||
         (setup && !window.options.capture.empty() && window.options.capture != L"idle"))) {
        window.start(false, window.options.play);
    }
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (window.reopen) options = std::move(window.options);
    return window.reopen;
}
}

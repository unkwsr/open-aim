#include "av/ui/rml_context.hpp"

#include "av/core/clock.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/log.hpp"
#include "rml_d3d11.hpp"

#include <RmlUi/Core.h>
#include <windows.h>
#include <windowsx.h>

#include <cstdio>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <vector>

namespace av {
namespace {

class FrameClock final : public Rml::SystemInterface {
public:
    double GetElapsedTime() override { return double(time_) / 1'000'000'000; }

    void SetClipboardText(const Rml::String& text) override
    {
        const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
        if (!size || !OpenClipboard(nullptr)) return;
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(size) * sizeof(wchar_t));
        if (memory) {
            if (auto* data = static_cast<wchar_t*>(GlobalLock(memory))) {
                MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, data, size);
                GlobalUnlock(memory);
                if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory)) memory = nullptr;
            }
            if (memory) GlobalFree(memory);
        }
        CloseClipboard();
    }

    void GetClipboardText(Rml::String& text) override
    {
        if (!OpenClipboard(nullptr)) return;
        if (const auto memory = GetClipboardData(CF_UNICODETEXT)) {
            if (const auto* data = static_cast<const wchar_t*>(GlobalLock(memory))) {
                const int size = WideCharToMultiByte(CP_UTF8, 0, data, -1, nullptr, 0, nullptr, nullptr);
                if (size > 0) {
                    std::string result(static_cast<std::size_t>(size), '\0');
                    WideCharToMultiByte(CP_UTF8, 0, data, -1, result.data(), size, nullptr, nullptr);
                    result.pop_back();
                    text = std::move(result);
                }
                GlobalUnlock(memory);
            }
        }
        CloseClipboard();
    }

    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override
    {
        log(type <= Rml::Log::LT_ERROR ? LogLevel::error : LogLevel::warning, message);
        return true;
    }

    void sample() { time_ = monotonic_ns(); }

private:
    std::uint64_t time_ = monotonic_ns();
};

std::vector<FileLayers> build_content_layers(const std::filesystem::path& data)
{
    std::vector<FileLayers> layers;
    wchar_t* configured{};
    std::size_t configured_size{};
    if (_wdupenv_s(&configured, &configured_size, L"AIMVAL_CONTENT") == 0 && configured) {
        const std::unique_ptr<wchar_t, decltype(&std::free)> owned(configured, &std::free);
        if (*owned.get()) {
            layers.emplace_back(std::vector<std::filesystem::path>{owned.get()});
        }
    }
    for (auto dir = data.parent_path(); !dir.empty(); dir = dir.parent_path()) {
        layers.push_back(FileLayers::from_content(dir));
        layers.emplace_back(std::vector<std::filesystem::path>{pack_root(dir)});
        if (dir == dir.root_path()) {
            break;
        }
    }
    return layers;
}

class LayerFiles final : public Rml::FileInterface {
public:
    explicit LayerFiles(const std::filesystem::path& data)
        : documents_({data}), content_(build_content_layers(data))
    {
        wchar_t windows[MAX_PATH];
        const UINT size = GetWindowsDirectoryW(windows, MAX_PATH);
        if (size && size < MAX_PATH) {
            fonts_ = std::filesystem::path(windows) / "Fonts";
        }
        if (const auto* cache = _wgetenv(L"AIMVAL_LOBBY_CACHE"); cache && *cache) {
            lobby_cache_ = cache;
        }
        if (const auto* appdata = _wgetenv(L"APPDATA"); appdata && *appdata) {
            creator_ = std::filesystem::path(appdata) / "AimVal" / "creator";
            if (lobby_cache_.empty()) {
                lobby_cache_ = std::filesystem::path(appdata) / "AimVal" / "lobby-cache";
            }
        }
    }

    std::optional<std::filesystem::path> resolve_path(std::string_view name) const
    {
        while (!name.empty() && (name.front() == '/' || name.front() == '\\')) {
            name.remove_prefix(1);
        }
        if (name.empty()) {
            return std::nullopt;
        }
        const std::u8string_view utf8(reinterpret_cast<const char8_t*>(name.data()), name.size());
        const std::filesystem::path key(utf8);
        // Generated Creator backdrops (minimap BMPs) live in the player data
        // folder, not in the read-only data layers.
        if (key.string().starts_with("creator/") && !creator_.empty()) {
            const auto path = creator_ / key.string().substr(8);
            std::error_code error;
            if (std::filesystem::is_regular_file(path, error)) {
                return path;
            }
        }
        if (key.string().starts_with("lobby-cache/") && !lobby_cache_.empty()) {
            const auto path = lobby_cache_ / key.string().substr(12);
            std::error_code error;
            if (std::filesystem::is_regular_file(path, error)) {
                return path;
            }
        }
        if (auto path = documents_.resolve(key)) {
            return path;
        }
        for (const auto& layer : content_) {
            if (auto path = layer.resolve(key)) {
                return path;
            }
        }
        return std::nullopt;
    }

    Rml::FileHandle Open(const Rml::String& name) override
    {
        // Expose the menu UI fonts and Windows CJK fallback fonts through this virtual path.
        if (name == "@bahnschrift.ttf" || name == "@segoeui.ttf" || name == "@segoeuib.ttf" ||
            name == "@malgun.ttf" || name == "@YuGothR.ttc" || name == "@msyh.ttc") {
            if (fonts_.empty()) {
                return 0;
            }
            const auto path = fonts_ / name.substr(1);
            return reinterpret_cast<Rml::FileHandle>(_wfopen(path.c_str(), L"rb"));
        }
        const auto path = resolve_path(name);
        return path ? reinterpret_cast<Rml::FileHandle>(_wfopen(path->c_str(), L"rb")) : 0;
    }

    void Close(Rml::FileHandle file) override { std::fclose(stream(file)); }

    size_t Read(void* buffer, size_t size, Rml::FileHandle file) override
    {
        return std::fread(buffer, 1, size, stream(file));
    }

    bool Seek(Rml::FileHandle file, long offset, int origin) override
    {
        return _fseeki64(stream(file), offset, origin) == 0;
    }

    size_t Tell(Rml::FileHandle file) override
    {
        const auto pos = _ftelli64(stream(file));
        return pos < 0 ? 0 : static_cast<size_t>(pos);
    }

private:
    static std::FILE* stream(Rml::FileHandle file)
    {
        return reinterpret_cast<std::FILE*>(file);
    }

    FileLayers documents_;
    std::vector<FileLayers> content_;
    std::filesystem::path fonts_;
    std::filesystem::path creator_;
    std::filesystem::path lobby_cache_;
};

Rml::Input::KeyIdentifier key_id(std::uintptr_t key)
{
    using namespace Rml::Input;
    if (key >= '0' && key <= '9') {
        return static_cast<KeyIdentifier>(KI_0 + (key - '0'));
    }
    if (key >= 'A' && key <= 'Z') {
        return static_cast<KeyIdentifier>(KI_A + (key - 'A'));
    }
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) {
        return static_cast<KeyIdentifier>(KI_NUMPAD0 + (key - VK_NUMPAD0));
    }
    switch (key) {
    case VK_SPACE: return KI_SPACE;
    case VK_BACK: return KI_BACK;
    case VK_TAB: return KI_TAB;
    case VK_RETURN: return KI_RETURN;
    case VK_ESCAPE: return KI_ESCAPE;
    case VK_PRIOR: return KI_PRIOR;
    case VK_NEXT: return KI_NEXT;
    case VK_END: return KI_END;
    case VK_HOME: return KI_HOME;
    case VK_LEFT: return KI_LEFT;
    case VK_UP: return KI_UP;
    case VK_RIGHT: return KI_RIGHT;
    case VK_DOWN: return KI_DOWN;
    case VK_DELETE: return KI_DELETE;
    case VK_SHIFT: case VK_LSHIFT: return KI_LSHIFT;
    case VK_RSHIFT: return KI_RSHIFT;
    case VK_CONTROL: case VK_LCONTROL: return KI_LCONTROL;
    case VK_RCONTROL: return KI_RCONTROL;
    case VK_MENU: case VK_LMENU: return KI_LMENU;
    case VK_RMENU: return KI_RMENU;
    case VK_DECIMAL: return KI_DECIMAL;
    case VK_ADD: return KI_ADD;
    case VK_SUBTRACT: return KI_SUBTRACT;
    case VK_OEM_1: return KI_OEM_1;
    case VK_OEM_PLUS: return KI_OEM_PLUS;
    case VK_OEM_COMMA: return KI_OEM_COMMA;
    case VK_OEM_MINUS: return KI_OEM_MINUS;
    case VK_OEM_PERIOD: return KI_OEM_PERIOD;
    case VK_OEM_2: return KI_OEM_2;
    case VK_OEM_3: return KI_OEM_3;
    case VK_OEM_4: return KI_OEM_4;
    case VK_OEM_5: return KI_OEM_5;
    case VK_OEM_6: return KI_OEM_6;
    case VK_OEM_7: return KI_OEM_7;
    default: return KI_UNKNOWN;
    }
}

int key_modifiers()
{
    int modifiers{};
    if (GetKeyState(VK_SHIFT) < 0) {
        modifiers |= Rml::Input::KM_SHIFT;
    }
    if (GetKeyState(VK_CONTROL) < 0) {
        modifiers |= Rml::Input::KM_CTRL;
    }
    if (GetKeyState(VK_MENU) < 0) {
        modifiers |= Rml::Input::KM_ALT;
    }
    if (GetKeyState(VK_CAPITAL) & 1) {
        modifiers |= Rml::Input::KM_CAPSLOCK;
    }
    if (GetKeyState(VK_NUMLOCK) & 1) {
        modifiers |= Rml::Input::KM_NUMLOCK;
    }
    return modifiers;
}

}

struct RmlContext::Impl {
    Impl(ID3D11Device* device, ID3D11DeviceContext* gpu, const std::filesystem::path& data)
        : renderer(device, gpu), files(data)
    {
        Rml::SetRenderInterface(&renderer);
        Rml::SetSystemInterface(&clock);
        Rml::SetFileInterface(&files);
        if (!Rml::Initialise()) {
            clear_interfaces();
            throw std::runtime_error("Could not initialize RmlUi");
        }
        ctx = Rml::CreateContext("player-menus", {1, 1});
        if (!ctx) {
            Rml::Shutdown();
            clear_interfaces();
            throw std::runtime_error("Could not create the RmlUi menu context");
        }

        Rml::LoadFontFace("@bahnschrift.ttf");
        Rml::LoadFontFace("@segoeui.ttf", true);
        Rml::LoadFontFace("@segoeuib.ttf");
        for (const char* fallback : {"@malgun.ttf", "@YuGothR.ttc", "@msyh.ttc"}) {
            if (Rml::FileHandle handle = files.Open(fallback)) {
                files.Close(handle);
                Rml::LoadFontFace(fallback, true);
            }
        }
    }

    ~Impl()
    {
        Rml::Shutdown();
        clear_interfaces();
    }

    static void clear_interfaces()
    {
        Rml::SetFileInterface(nullptr);
        Rml::SetSystemInterface(nullptr);
        Rml::SetRenderInterface(nullptr);
    }

    RmlD3D11 renderer;
    LayerFiles files;
    FrameClock clock;
    Rml::Context* ctx{};
};

RmlContext::RmlContext(ID3D11Device* device, ID3D11DeviceContext* gpu,
                       const std::filesystem::path& data)
    : impl_(std::make_unique<Impl>(device, gpu, data)) {}

RmlContext::~RmlContext() = default;

Rml::Context& RmlContext::context() const { return *impl_->ctx; }

void RmlContext::render(int width, int height)
{
    if (width <= 0 || height <= 0) {
        return;
    }
    impl_->clock.sample();
    const Rml::Vector2i size(width, height);
    if (context().GetDimensions() != size) {
        context().SetDimensions(size);
    }
    context().Update();
    impl_->renderer.begin(width, height);
    context().Render();
    impl_->renderer.end();
}

bool RmlContext::has_asset(std::string_view relative_path) const
{
    return impl_->files.resolve_path(relative_path).has_value();
}

bool RmlContext::process_message(void* window_handle, unsigned msg,
                                 std::uintptr_t wp, std::intptr_t lp)
{
    auto* hwnd = static_cast<HWND>(window_handle);
    auto& ctx = context();
    const int modifiers = key_modifiers();
    const auto move_pointer = [&] {
        RECT area{};
        const auto dimensions = ctx.GetDimensions();
        if (hwnd && GetClientRect(hwnd, &area) && area.right > 0 && area.bottom > 0) {
            ctx.ProcessMouseMove(GET_X_LPARAM(lp) * dimensions.x / area.right,
                                 GET_Y_LPARAM(lp) * dimensions.y / area.bottom, modifiers);
        } else {
            ctx.ProcessMouseMove(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), modifiers);
        }
    };
    switch (msg) {
    case WM_MOUSEMOVE:
        move_pointer();
        return true;
    case WM_MOUSELEAVE:
        ctx.ProcessMouseLeave();
        return true;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN: {
        move_pointer();
        if (hwnd) {
            SetCapture(hwnd);
        }
        const int button = msg == WM_LBUTTONDOWN ? 0 : msg == WM_RBUTTONDOWN ? 1 : 2;
        ctx.ProcessMouseButtonDown(button, modifiers);
        return true;
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP: {
        move_pointer();
        if (hwnd && GetCapture() == hwnd) {
            ReleaseCapture();
        }
        const int button = msg == WM_LBUTTONUP ? 0 : msg == WM_RBUTTONUP ? 1 : 2;
        ctx.ProcessMouseButtonUp(button, modifiers);
        return true;
    }
    case WM_MOUSEWHEEL:
        ctx.ProcessMouseWheel(
            Rml::Vector2f{0.f, -float(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA}, modifiers);
        return true;
    case WM_MOUSEHWHEEL:
        ctx.ProcessMouseWheel(
            Rml::Vector2f{float(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA, 0.f}, modifiers);
        return true;
    case WM_KEYDOWN:
    case WM_KEYUP:
        if (const auto key = key_id(wp); key != Rml::Input::KI_UNKNOWN) {
            if (msg == WM_KEYDOWN) {
                ctx.ProcessKeyDown(key, modifiers);
            } else {
                ctx.ProcessKeyUp(key, modifiers);
            }
            return true;
        }
        return false;
    case WM_CHAR:
        if (wp >= 32 && wp != 127) {
            ctx.ProcessTextInput(static_cast<Rml::Character>(wp));
            return true;
        }
        return false;
    default:
        return false;
    }
}

}

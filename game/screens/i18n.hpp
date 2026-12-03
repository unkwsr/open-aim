#pragma once

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace aimval {

struct LocaleInfo {
    std::string_view id;
    std::string_view native_name;
    std::string_view english_name;
    std::string_view html_lang;
};

inline constexpr std::array<LocaleInfo, 4> supported_locales{{
    {"en", "English", "English", "en"},
    {"ko", "\xed\x95\x9c\xea\xb5\xad\xec\x96\xb4", "Korean", "ko"},
    {"ja", "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e", "Japanese", "ja"},
    {"zh", "\xe4\xb8\xad\xe6\x96\x87", "Chinese (Simplified)", "zh-CN"},
}};

const LocaleInfo& locale_info(std::string_view code);
std::string normalize_locale(std::string_view code);

class I18nCatalog {
public:
    static I18nCatalog load(const std::filesystem::path& root, std::string_view code);
    static std::optional<std::filesystem::path> resolve_file(const std::filesystem::path& root,
                                                             std::string_view code);

    [[nodiscard]] const std::string& code() const noexcept { return code_; }
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }
    [[nodiscard]] std::size_t entry_count() const noexcept { return exact_.size() + shapes_.size(); }

    [[nodiscard]] std::string translate(std::string_view text) const;

private:
    struct ShapeEntry {
        std::vector<std::string> literals;
        std::string target;
        bool allow_loose{};
    };

    std::string translate_exact_or_shape(std::string_view text) const;

    std::string code_{"en"};
    bool loaded_{};
    std::map<std::string, std::string, std::less<>> exact_;
    std::map<std::string, std::string, std::less<>> lower_;
    std::map<std::string, std::string, std::less<>> shapes_;
    std::vector<ShapeEntry> patterns_;
};

}

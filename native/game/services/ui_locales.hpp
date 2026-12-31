#pragma once

#include <array>
#include <string_view>

namespace aimval {

struct LocaleInfo {
    std::string_view id;
    std::string_view native_name;
    std::string_view english_name;
    std::string_view html_lang;
};

inline constexpr std::array<LocaleInfo, 7> supported_locales{{
    {"en", "English", "English", "en"},
    {"ko", "\xed\x95\x9c\xea\xb5\xad\xec\x96\xb4", "Korean", "ko"},
    {"ja", "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e", "Japanese", "ja"},
    {"zh", "\xe4\xb8\xad\xe6\x96\x87", "Chinese (Simplified)", "zh-CN"},
    {"ru", "\xd0\xa0\xd1\x83\xd1\x81\xd1\x81\xd0\xba\xd0\xb8\xd0\xb9", "Russian", "ru"},
    {"pt-BR", "Portugu\xc3\xaas (Brasil)", "Portuguese (Brazil)", "pt-BR"},
    {"es-419", "Espa\xc3\xb1ol (Latinoam\xc3\xa9rica)", "Spanish (Latin America)", "es-419"},
}};

constexpr const LocaleInfo* find_ui_locale(std::string_view code)
{
    for (const auto& entry : supported_locales)
        if (entry.id == code) return &entry;
    return nullptr;
}

}

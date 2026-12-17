#include "i18n.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <optional>

namespace aimval {
namespace {
namespace fs = std::filesystem;

std::string to_lower_ascii(std::string_view text)
{
    std::string out(text);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

std::string trim_ascii(std::string_view text)
{
    std::size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return std::string(text.substr(start, end - start));
}

bool is_all_upper_ascii(std::string_view text)
{
    bool has_alpha = false;
    for (char ch : text) {
        const auto uch = static_cast<unsigned char>(ch);
        if (std::isalpha(uch)) {
            has_alpha = true;
            if (std::islower(uch)) {
                return false;
            }
        }
    }
    return has_alpha;
}

bool is_numeric_token(std::string_view text)
{
    if (text.empty()) {
        return false;
    }
    for (char ch : text) {
        const auto uch = static_cast<unsigned char>(ch);
        if (!std::isdigit(uch) && ch != '.' && ch != ',' && ch != ':' && ch != '%' &&
            ch != '+' && ch != '-' && ch != '/' && ch != ' ') {
            return false;
        }
    }
    return true;
}

// Extract numeric runs and replace them with "{}" to match runtime.js number shapes.
std::pair<std::string, std::vector<std::string>> extract_numbers(std::string_view text)
{
    std::string shape;
    std::vector<std::string> nums;
    std::size_t i = 0;
    while (i < text.size()) {
        const bool signed_digit = (text[i] == '-' || text[i] == '+') && i + 1 < text.size() &&
                                  std::isdigit(static_cast<unsigned char>(text[i + 1]));
        if (signed_digit || std::isdigit(static_cast<unsigned char>(text[i]))) {
            const std::size_t start = i;
            if (text[i] == '-' || text[i] == '+') {
                ++i;
            }
            while (i < text.size()) {
                const char c = text[i];
                if (std::isdigit(static_cast<unsigned char>(c))) {
                    ++i;
                } else if ((c == '.' || c == ',' || c == ':') && i + 1 < text.size() &&
                           std::isdigit(static_cast<unsigned char>(text[i + 1]))) {
                    ++i;
                } else {
                    break;
                }
            }
            nums.emplace_back(text.substr(start, i - start));
            shape += "{}";
        } else {
            shape.push_back(text[i]);
            ++i;
        }
    }
    return {shape, nums};
}

// Port: open-aim app/i18n/runtime.js:30-34 @f74986c.
std::string fill_slots(std::string_view pattern, const std::vector<std::string>& parts)
{
    std::string out;
    std::size_t next_auto = 0;
    for (std::size_t i = 0; i < pattern.size();) {
        if (pattern[i] == '{') {
            const std::size_t close = pattern.find('}', i + 1);
            if (close != std::string_view::npos) {
                const auto inside = pattern.substr(i + 1, close - (i + 1));
                bool digits_only = true;
                for (char ch : inside) {
                    if (!std::isdigit(static_cast<unsigned char>(ch))) {
                        digits_only = false;
                        break;
                    }
                }
                if (digits_only) {
                    std::size_t idx = 0;
                    if (inside.empty()) {
                        idx = next_auto++;
                    } else {
                        const std::size_t one_based = std::stoull(std::string(inside));
                        idx = one_based > 0 ? one_based - 1 : 0;
                    }
                    if (idx < parts.size()) {
                        out += parts[idx];
                    }
                    i = close + 1;
                    continue;
                }
            }
        }
        out.push_back(pattern[i]);
        ++i;
    }
    return out;
}

fs::path env_path(const wchar_t* name)
{
    wchar_t* value{};
    std::size_t size{};
    if (_wdupenv_s(&value, &size, name) != 0 || !value) {
        return {};
    }
    const std::unique_ptr<wchar_t, decltype(&std::free)> owned(value, &std::free);
    return owned.get();
}

}

const LocaleInfo& locale_info(std::string_view code)
{
    for (const auto& entry : supported_locales) {
        if (entry.id == code) {
            return entry;
        }
    }
    return supported_locales.front();
}

std::string normalize_locale(std::string_view code)
{
    for (const auto& entry : supported_locales) {
        if (entry.id == code) {
            return std::string(entry.id);
        }
    }
    return "en";
}

std::optional<fs::path> I18nCatalog::resolve_file(const fs::path& root, std::string_view code)
{
    const auto normalized = normalize_locale(code);
    if (normalized == "en") {
        return std::nullopt;
    }
    const fs::path relative = fs::path("i18n") / (normalized + ".json");
    std::vector<fs::path> search_roots;
    const auto add_root = [&](const fs::path& dir) {
        if (!dir.empty()) {
            search_roots.push_back(dir);
        }
    };
    const auto configured_upstream = env_path(L"AIMVAL_UPSTREAM");
    const auto configured_assets = env_path(L"AIMVAL_ASSETS");
    for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
        add_root(dir / "data" / "overrides");
        add_root(dir);
        if (dir == dir.root_path()) {
            break;
        }
    }
    add_root(configured_assets);
    if (!configured_upstream.empty()) {
        add_root(configured_upstream / "base");
        add_root(configured_upstream / "app" / "site");
        add_root(configured_upstream / "app");
    }
    for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
        const auto upstream = dir / ".upstream" / "open-aim";
        add_root(upstream / "base");
        add_root(upstream / "app" / "site");
        add_root(upstream / "app");
        if (dir == dir.root_path()) {
            break;
        }
    }
    av::FileLayers layers(std::move(search_roots));
    return layers.resolve(relative);
}

// Port: open-aim app/i18n/runtime.js:22-94 @f74986c.
I18nCatalog I18nCatalog::load(const fs::path& root, std::string_view code)
{
    I18nCatalog catalog;
    catalog.code_ = normalize_locale(code);
    if (catalog.code_ == "en") {
        catalog.loaded_ = true;
        return catalog;
    }
    const auto file = resolve_file(root, catalog.code_);
    if (!file) {
        return catalog;
    }
    try {
        const auto doc = av::read_json(*file);
        if (!doc.is_object()) {
            return catalog;
        }
        for (const auto& [key, val] : doc.items()) {
            if (!val.is_string()) {
                continue;
            }
            const auto value = val.get<std::string>();
            if (value.empty()) {
                continue;
            }
            if (key.find("{}") != std::string::npos) {
                catalog.shapes_.emplace(key, value);
                ShapeEntry entry;
                std::size_t pos = 0;
                while (true) {
                    const std::size_t hit = key.find("{}", pos);
                    if (hit == std::string::npos) {
                        entry.literals.push_back(key.substr(pos));
                        break;
                    }
                    entry.literals.push_back(key.substr(pos, hit - pos));
                    pos = hit + 2;
                }
                entry.target = value;
                entry.allow_loose = !key.starts_with("{}");
                if (entry.literals.size() >= 2) {
                    catalog.patterns_.push_back(std::move(entry));
                }
            } else {
                catalog.exact_.emplace(key, value);
                catalog.lower_.emplace(to_lower_ascii(key), value);
                const auto [key_shape, key_nums] = extract_numbers(key);
                if (!key_nums.empty()) {
                    const auto [val_shape, val_nums] = extract_numbers(value);
                    if (key_nums == val_nums && !catalog.shapes_.contains(key_shape)) {
                        catalog.shapes_.emplace(key_shape, val_shape);
                    }
                }
            }
        }
        std::ranges::sort(catalog.patterns_, [](const ShapeEntry& a, const ShapeEntry& b) {
            std::size_t len_a = 0, len_b = 0;
            for (const auto& s : a.literals) {
                len_a += s.size();
            }
            for (const auto& s : b.literals) {
                len_b += s.size();
            }
            return len_a > len_b;
        });
        catalog.loaded_ = true;
    } catch (const std::exception&) {
        catalog.exact_.clear();
        catalog.lower_.clear();
        catalog.shapes_.clear();
        catalog.patterns_.clear();
        catalog.loaded_ = false;
    }
    return catalog;
}

std::string I18nCatalog::translate_exact_or_shape(std::string_view text) const
{
    if (const auto it = exact_.find(text); it != exact_.end()) {
        return it->second;
    }
    const auto [shape, numbers] = extract_numbers(text);
    if (!numbers.empty()) {
        if (const auto it = shapes_.find(shape); it != shapes_.end()) {
            return fill_slots(it->second, numbers);
        }
    }
    for (const auto& entry : patterns_) {
        if (!text.starts_with(entry.literals.front()) || !text.ends_with(entry.literals.back())) {
            continue;
        }
        std::size_t cursor = entry.literals.front().size();
        const std::size_t end_limit = text.size() - entry.literals.back().size();
        if (cursor > end_limit) {
            continue;
        }
        std::vector<std::string> captures;
        bool matched = true;
        for (std::size_t i = 1; i + 1 < entry.literals.size(); ++i) {
            const auto& sep = entry.literals[i];
            const std::size_t found = sep.empty() ? end_limit : text.find(sep, cursor);
            if (found == std::string_view::npos || found > end_limit || found == cursor) {
                matched = false;
                break;
            }
            captures.emplace_back(text.substr(cursor, found - cursor));
            cursor = found + sep.size();
        }
        if (!matched || cursor >= end_limit) {
            continue;
        }
        captures.emplace_back(text.substr(cursor, end_limit - cursor));
        std::vector<std::string> translated_parts;
        bool parts_ok = true;
        for (const auto& part : captures) {
            const auto trimmed = trim_ascii(part);
            if (trimmed.empty() || is_numeric_token(trimmed)) {
                translated_parts.push_back(part);
                continue;
            }
            const auto sub = translate_exact_or_shape(trimmed);
            if (sub != trimmed) {
                translated_parts.push_back(sub);
            } else if (entry.allow_loose) {
                translated_parts.push_back(part);
            } else {
                parts_ok = false;
                break;
            }
        }
        if (parts_ok) {
            return fill_slots(entry.target, translated_parts);
        }
    }
    if (is_all_upper_ascii(text)) {
        if (const auto it = lower_.find(to_lower_ascii(text)); it != lower_.end()) {
            return it->second;
        }
    }
    return std::string(text);
}

std::string I18nCatalog::translate(std::string_view text) const
{
    if (code_ == "en" || text.empty() || !loaded_) {
        return std::string(text);
    }
    const auto trimmed = trim_ascii(text);
    if (trimmed.empty()) {
        return std::string(text);
    }
    return translate_exact_or_shape(trimmed);
}

}

#pragma once
#include <string_view>

namespace av::installer {
// Production Ed25519 public key. Fill in the 64 lowercase hex digits from keygen.mjs.
inline constexpr std::string_view production_public_key = "3216e16bd7e5180cc55be87d3044fa1a0e7e92c302a183b95c531a16835aafe8";
}

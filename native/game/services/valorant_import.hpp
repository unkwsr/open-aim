#pragma once

#include "player_settings.hpp"

namespace aimval {

std::filesystem::path valorant_config_root();
bool valorant_running();
bool import_valorant(const std::vector<std::filesystem::path>&, PlayerSettings&);

}

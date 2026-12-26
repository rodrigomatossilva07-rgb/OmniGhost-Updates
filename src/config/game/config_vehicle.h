#pragma once

#include "../core/config_manager.h"
#include "../core/config_core.h"
#include <sstream>

namespace config_manager {


void SerializeVehicle(std::ostringstream& o);
bool DeserializeVehicle(const std::string& key, const std::string& val);

}
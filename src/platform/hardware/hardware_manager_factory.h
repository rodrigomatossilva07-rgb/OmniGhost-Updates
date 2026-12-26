#pragma once

#include "ihardware_manager.h"
#include "platform/core/expected.h"
#include <memory>

namespace OmniGhost::Platform {





class HardwareManagerFactory final {
public:
    Expected<std::unique_ptr<IHardwareManager>> Create() {
        return Expected<std::unique_ptr<IHardwareManager>>(std::make_unique<Hardware::Manager>());
    }
};

}

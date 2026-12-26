#pragma once

#include "idma_thread_pool.h"
#include "dma_thread_pool.h"
#include "platform/core/expected.h"
#include <memory>

namespace OmniGhost::Platform {





class DmaThreadPoolFactory final {
public:
    Expected<std::unique_ptr<IDmaThreadPool>> Create(size_t threadCount = 0) {
        if (threadCount == 0) {
            threadCount = std::thread::hardware_concurrency();
        }
        return Expected<std::unique_ptr<IDmaThreadPool>>(std::make_unique<DmaThreadPool>(threadCount));
    }
};

}

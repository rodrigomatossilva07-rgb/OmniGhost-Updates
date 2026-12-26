#include "igame_module.h"
#include "Cs2/core/cs2_game_module.h"
#include "Fivem/core/fivem_game_module.h"
#include "Fortnite/core/fortnite_game_module.h"
#include "Rust/core/rust_game_module.h"
#include "Warzone/core/warzone_game_module.h"
#include "Apex/core/apex_game_module.h"
#include "RobRun/core/rob_run_game_module.h"

namespace OmniGhost::Games {

namespace {
    struct GameModuleRegistrar {
        GameModuleRegistrar() {
            auto& registry = GameModuleRegistry::Instance();

            registry.RegisterFactory(
                std::make_unique<GameModuleFactoryImpl<CS2GameModule>>()
            );
            registry.RegisterFactory(
                std::make_unique<GameModuleFactoryImpl<FiveMGameModule>>()
            );
            registry.RegisterFactory(
                std::make_unique<GameModuleFactoryImpl<FortniteGameModule>>()
            );
            registry.RegisterFactory(
                std::make_unique<GameModuleFactoryImpl<RustGameModule>>()
            );
            registry.RegisterFactory(
                std::make_unique<GameModuleFactoryImpl<WarzoneGameModule>>()
            );
            registry.RegisterFactory(
                std::make_unique<GameModuleFactoryImpl<ApexGameModule>>()
            );
            registry.RegisterFactory(
                std::make_unique<GameModuleFactoryImpl<RobRunGameModule>>()
            );
        }
    };

    static GameModuleRegistrar g_gameModuleRegistrar;
}

}


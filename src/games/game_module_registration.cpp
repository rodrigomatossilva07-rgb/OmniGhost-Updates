#include "igame_module.h"
#include "Cs2/cs2_game_module.h"
#include "Fivem/fivem_game_module.h"
#include "Fortnite/fortnite_game_module.h"
#include "Rust/rust_game_module.h"
#include "Warzone/warzone_game_module.h"
#include "Apex/apex_game_module.h"
#include "RobRun/rob_run_game_module.h"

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

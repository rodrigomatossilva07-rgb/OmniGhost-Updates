# Advanced Config Manager CMakeLists.txt
# Backup/Restore, Cloud Sync, Game Profiles
# NOTE: Subdirectory not activated by root CMakeLists.txt (config_manager_advanced.cpp missing).
# Kept for reference only; no sources compiled.

add_library(omnighost_config_advanced STATIC
    # config_manager_advanced.cpp - missing
    # config_backup.cpp - removed (unused)
    # config_cloud_sync.cpp - removed (unused)
    # game_profile_manager.cpp - removed (unused)
    # config_migration.cpp - removed (unused)
)

target_include_directories(omnighost_config_advanced PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../
)

target_link_libraries(omnighost_config_advanced PRIVATE
    omnighost_security
    nlohmann_json::nlohmann_json
    fmt::fmt
    spdlog::spdlog
)

if (WIN32)
    target_link_libraries(omnighost_config_advanced PRIVATE
        winhttp
        bcrypt
        crypt32
    )
endif()

# Install headers
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/
    DESTINATION include/omnighost/config/advanced
    FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp"
)
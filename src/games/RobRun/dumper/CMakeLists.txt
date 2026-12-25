# RobRun IL2CPP Dumper - CMakeLists.txt
cmake_minimum_required(VERSION 3.16)

project(RobRunDumper LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

include_directories(${CMAKE_CURRENT_SOURCE_DIR})

set(DUMPER_SOURCES
    main.cpp
    dumper.cpp
)

add_executable(RobRunDumper ${DUMPER_SOURCES})

target_compile_options(RobRunDumper PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<CXX_COMPILER_ID:MSVC>:/bigobj>
    $<$<AND:$<CXX_COMPILER_ID:MSVC>,$<CONFIG:Release>>:/O2>
    $<$<AND:$<CXX_COMPILER_ID:MSVC>,$<CONFIG:Debug>>:/Od>
)

target_link_libraries(RobRunDumper PRIVATE
    Version.lib
    Setupapi.lib
    Cfgmgr32.lib
    Winhttp.lib
    Bcrypt.lib
)

add_custom_command(TARGET RobRunDumper POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/config.json
        $<TARGET_FILE_DIR:RobRunDumper>
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Copying config.json to output directory"
)

install(TARGETS RobRunDumper RUNTIME DESTINATION bin)
install(FILES config.json DESTINATION bin)

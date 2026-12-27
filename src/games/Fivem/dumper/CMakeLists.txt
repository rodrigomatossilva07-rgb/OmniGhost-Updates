cmake_minimum_required(VERSION 3.20)
project(FiveMOffsetDumper LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(fivem_dumper WIN32
    emf_main.cpp
    emf_scanner.cpp
    emf_db.cpp
    dumper.rc
    imgui/imgui.cpp
    imgui/imgui_draw.cpp
    imgui/imgui_widgets.cpp
    imgui/imgui_impl_dx11.cpp
    imgui/imgui_impl_win32.cpp
)

target_include_directories(fivem_dumper PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/imgui
)

target_compile_definitions(fivem_dumper PRIVATE _CRT_SECURE_NO_WARNINGS)

target_link_libraries(fivem_dumper PRIVATE
    d3d11
    dxgi
    user32
    gdi32
    comdlg32
    shell32
)

target_compile_options(fivem_dumper PRIVATE /utf-8 /W3)

set_target_properties(fivem_dumper PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_BINARY_DIR}/Release
    RUNTIME_OUTPUT_DIRECTORY_DEBUG ${CMAKE_BINARY_DIR}/Debug
)
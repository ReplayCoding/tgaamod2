add_library(
    tgaamod2 MODULE
    dll.cpp
    dti_dump.cpp
    module.cpp
    mt/mt.cpp
    modules/file_patcher.cpp
    modules/allow_graphics_debugger.cpp
    modules/overlay.cpp
    modules/scenario_status.cpp
    modules/dial_code_changer.cpp
)

set_target_properties(
    tgaamod2 PROPERTIES
    OUTPUT_NAME "dinput8"
    INTERPROCEDURAL_OPTIMIZATION ON
)
install(TARGETS tgaamod2 DESTINATION ".")

install(FILES $<TARGET_PDB_FILE:tgaamod2> DESTINATION "." OPTIONAL)

target_compile_definitions(
    tgaamod2 PRIVATE
    $<$<CONFIG:Debug>:IS_DEBUG>
    $<IF:$<CONFIG:Debug>,
        SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_TRACE,
        SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_DEBUG
    >
)

target_include_directories(tgaamod2 PRIVATE ${CMAKE_CURRENT_LIST_DIR})

find_package(spdlog CONFIG REQUIRED)
find_package(safetyhook CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)

target_link_libraries(tgaamod2 PRIVATE spdlog::spdlog safetyhook::safetyhook fmt::fmt imgui::imgui)
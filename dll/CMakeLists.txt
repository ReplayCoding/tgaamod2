add_library(
    tgaamod2 SHARED
    dll.cpp
    mt/mt.cpp
    modules/loose_loader.cpp "mt/resource.h" "func.h")

target_include_directories(tgaamod2 PRIVATE ${CMAKE_CURRENT_LIST_DIR})

find_package(spdlog CONFIG REQUIRED)
find_package(safetyhook CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)

target_link_libraries(tgaamod2 PRIVATE spdlog::spdlog safetyhook::safetyhook fmt::fmt)
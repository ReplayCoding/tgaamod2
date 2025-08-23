find_package(spdlog CONFIG REQUIRED)

add_executable(loader main.cpp)
add_dependencies(loader tgaamod2)
target_link_libraries(loader PRIVATE spdlog::spdlog)
find_package(spdlog CONFIG REQUIRED)

add_executable(loader main.cpp)
install(TARGETS loader DESTINATION ".")
install(FILES $<TARGET_PDB_FILE:loader> DESTINATION "." OPTIONAL)
add_dependencies(loader tgaamod2)
target_link_libraries(loader PRIVATE spdlog::spdlog)
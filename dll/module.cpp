#include "module.h"

Module* Module::g_modules = {};
void Module::init() {}
void Module::pre_main() {}
void Module::pre_game_loop(MtObject* skeleton_main) {}
void Module::draw_overlay() {}
void ModuleMenu::draw_menu() {}
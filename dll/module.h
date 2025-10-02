#pragma once

#include "mt/mt.h"

struct Module {
	// Called before application main thread starts (_start)
	virtual void init();
	// Called before WinMain is called, after static initializers have been run (WinMain)
	virtual void pre_main();
	// Called before the game engine loop is about to run, but after systems have been set up (sSkeletonMain::sSkeletonMain)
	virtual void pre_game_loop(MtObject* skeleton_main);
	
	// Draws a noninteractive fullscreen overlay
	virtual void draw_overlay();

	static Module* g_modules;
	static inline void register_module(Module* module) {
		Module* prev_module = g_modules;
		module->m_next = prev_module;
		g_modules = module;
	}
	Module* m_next = nullptr;
	const char* m_name = nullptr;
};

struct ModuleMenu {
	virtual void draw_menu() = 0;
};

#define REGISTER_MODULE(module) \
	struct _RegisterModule_##module { \
		_RegisterModule_##module() { \
			auto instance = new module(); \
			instance->m_name = #module;\
			Module::register_module(instance); \
		} \
	}; \
	static _RegisterModule_##module _s_register_module_##module;
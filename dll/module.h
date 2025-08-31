#pragma once

struct Module {
	// Called before application main thread starts
	virtual void init();
	// Called right before WinMain is called, after static initializers have been run
	virtual void pre_main();

	static Module* g_modules;
	static inline void register_module(Module* module) {
		Module* prev_module = g_modules;
		module->m_next = prev_module;
		g_modules = module;
	}
	Module* m_next = nullptr;
};

#define REGISTER_MODULE(module) \
	struct _RegisterModule_##module { \
		_RegisterModule_##module() { \
			Module::register_module(new module()); \
		} \
	}; \
	static _RegisterModule_##module _s_register_module_##module;
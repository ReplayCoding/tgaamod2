#include "module.h"

#include <windows.h>
#include <safetyhook.hpp>

static safetyhook::InlineHook s_d3dperf_getstatus_hook;
DWORD WINAPI d3dperf_getstatus_hook_impl() {
	// the game refuses to launch if a graphics debugger is attached
	return 0;
};

class AllowGraphicsDebuggerModule : public Module {
	virtual void init() {
		HMODULE d3d9_module = LoadLibraryA("d3d9.dll");
		auto d3dperf_getstatus = GetProcAddress(d3d9_module, "D3DPERF_GetStatus");

		s_d3dperf_getstatus_hook = safetyhook::create_inline(d3dperf_getstatus, d3dperf_getstatus_hook_impl);
	}
};
REGISTER_MODULE(AllowGraphicsDebuggerModule);
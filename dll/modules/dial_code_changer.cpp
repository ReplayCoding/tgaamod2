#include "module.h"
#include "offsets.h"
#include "mt/mt.h"

#include <memory>
#include <safetyhook.hpp>
#include <spdlog/spdlog.h>

static safetyhook::InlineHook s_dial_unlock_ctrl_constructor_hook;
MtObject* dial_unlock_ctrl_constructor_hook(uintptr_t this_) {
	SPDLOG_DEBUG("Changing dial code");
	auto ret = s_dial_unlock_ctrl_constructor_hook.call<MtObject*>(this_);
	// copy the jpn settings to eng
	memcpy((void*)(this_ + 0x5c), (void*)(this_ + 0x4c), 0x10);
	return ret;
}


struct DialCodeChangerModule : public Module {
	virtual void pre_game_loop(MtObject* skeleton_main) {
		s_dial_unlock_ctrl_constructor_hook = safetyhook::create_inline(offsets::udialunlockctrl_constructor, dial_unlock_ctrl_constructor_hook);
	}
};
REGISTER_MODULE(DialCodeChangerModule)
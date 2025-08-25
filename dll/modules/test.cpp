#include "module.h"

#include <spdlog/spdlog.h>

class TestModule: public Module {
	virtual ~TestModule() {};

	virtual void init() {
		spdlog::info("Test module inited");
	}
};
REGISTER_MODULE(TestModule);
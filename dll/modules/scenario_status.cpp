#include "module.h"
#include "mt/mt.h"

#include <memory>
#include <imgui.h>

MtObject** s_sscenario = nullptr;

struct ScenarioStatusModule : public Module {
	virtual void pre_game_loop(MtObject* skeleton_main) {
		std::unique_ptr<MtPropertyList> prop_list("MtPropertyList"_dti->newInstance<MtPropertyList>());
		skeleton_main->createProperty(prop_list.get());

		s_sscenario = reinterpret_cast<MtObject**>(prop_list->find("mpScenario")->mpAdr);
	}
	
	virtual void draw_overlay() {
		std::unique_ptr<MtPropertyList> prop_list("MtPropertyList"_dti->newInstance<MtPropertyList>());
		(*s_sscenario)->createProperty(prop_list.get());

		ImGui::Text("Scenario type: %s", (*s_sscenario)->getDTI()->mName);

		auto life =        prop_list->find("mLife")->getValue<uint32_t>();
		auto sce_mode =    prop_list->find("mSceMode")->getValue<uint32_t>();
		auto scene_no =    prop_list->find("mSceneNo")->getValue<uint32_t>();
		auto chapter_no =  prop_list->find("mChapterNo")->getValue<uint32_t>();
		auto scenario_no = prop_list->find("mScenarioNo")->getValue<uint32_t>();
		ImGui::Text("Life: %d", life);
		ImGui::Text("Sce mode: %d", sce_mode);
		ImGui::Text("Scene no.: %d", scene_no);
		ImGui::Text("Chapter no.: %d", chapter_no);
		ImGui::Text("Scenario no.: %d", scenario_no);
	}
};
REGISTER_MODULE(ScenarioStatusModule)
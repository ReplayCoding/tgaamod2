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

		auto life =        *reinterpret_cast<uint32_t*>(prop_list->find("mLife")->mpAdr);
		auto sce_mode =    *reinterpret_cast<uint32_t*>(prop_list->find("mSceMode")->mpAdr);
		auto scene_no =    *reinterpret_cast<uint32_t*>(prop_list->find("mSceneNo")->mpAdr);
		auto chapter_no =  *reinterpret_cast<uint32_t*>(prop_list->find("mChapterNo")->mpAdr);
		auto scenario_no = *reinterpret_cast<uint32_t*>(prop_list->find("mScenarioNo")->mpAdr);
		ImGui::Text("Life: %d", life);
		ImGui::Text("Sce mode: %d", sce_mode);
		ImGui::Text("Scene no.: %d", scene_no);
		ImGui::Text("Chapter no.: %d", chapter_no);
		ImGui::Text("Scenario no.: %d", scenario_no);
	}
};
REGISTER_MODULE(ScenarioStatusModule)
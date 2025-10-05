#include "module.h"
#include "mt/mt.h"

#include <vector>
#include <spdlog/spdlog.h>
#include <algorithm>
#include <imgui.h>
#include <string_view>

static std::vector<MtDTI*> s_dtis = {};

struct StructViewerModule: public Module, public ModuleMenu {
	virtual void pre_main() {
		for (size_t bucket_index = 0; bucket_index < MtDTI::HASH_TABLE_SIZE; bucket_index++) {
			MtDTI* dti = MtDTI::mpHashTable[bucket_index];
			while (dti != nullptr) {
				s_dtis.push_back(dti);
				dti = dti->mpLink;
			}
		}

		std::sort(s_dtis.begin(), s_dtis.end(), [](MtDTI* a, MtDTI* b) {
			return std::string_view(a->mName) > std::string_view(b->mName);
		});
	}

	virtual void draw_menu() {
		static char s_dti_search_text[64] = {};
		ImGui::InputText("Search", s_dti_search_text, sizeof(s_dti_search_text));
		for (auto dti : s_dtis) {
			if (!std::string_view(dti->mName).contains(s_dti_search_text)) {
				continue;
			}

			if (ImGui::CollapsingHeader(dti->mName)) {
				if (dti->mpParent != nullptr) {
					ImGui::Text("Parent: %s", dti->mpParent->mName);
				}
				ImGui::Text("Size: %d (inaccurate)", dti->mSize);
				ImGui::Text("Attr: %d", dti->mAttr);
				ImGui::Text("Allocator index: %d", dti->mAllocatorIndex);
				ImGui::Text("ID: %08x", dti->mID);
			}
		}
	}
};
REGISTER_MODULE(StructViewerModule)
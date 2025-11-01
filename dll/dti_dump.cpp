#include "dti_dump.h"
#include "mt/mt.h"
#include "offsets.h"

#include <span>
#include <vector>
#include <algorithm>
#include <bit>
#include <fstream>
#include <spdlog/spdlog.h>
#include <windows.h>
#include <nlohmann/json.hpp>
#include <safetyhook.hpp>
#include <unordered_map>

static safetyhook::InlineHook s_mtdti_constructor_hook = {};
static std::unordered_map<uintptr_t, uint32_t> s_dti_size_map = {}; // address -> size

struct MemberFunctionPointer {
	uintptr_t func;
};
static_assert(sizeof(MemberFunctionPointer) == sizeof(void (MtObject::*)(uint32_t)));

struct DumpedProp {
	const char* name;
	uint32_t type;
	uint32_t attr;
	uint32_t index;

	uintptr_t owner;
	std::optional<uintptr_t> address;
	std::optional<uint32_t> count;
	std::optional<MemberFunctionPointer> getter;
	std::optional<MemberFunctionPointer> count_getter;
	std::optional<MemberFunctionPointer> setter;
	std::optional<MemberFunctionPointer> count_setter;
};

std::string convert_sjis_to_utf8(const char* sjis) {
	// TODO
	return sjis;
}

static void to_json(nlohmann::ordered_json& j, const MemberFunctionPointer& mfp) {
	j["func"] = mfp.func;
}

static void to_json(nlohmann::ordered_json& j, const DumpedProp& prop) {
	j["name"] = convert_sjis_to_utf8(prop.name);
	j["type"] = prop.type;
	j["attr"] = prop.attr;
	j["index"] = prop.index;
	j["owner"] = prop.owner;
	j["address"] = prop.address;
	j["count"] = prop.count;
	j["getter"] = prop.getter;
	j["count_getter"] = prop.count_getter;
	j["setter"] = prop.setter;
	j["count_setter"] = prop.count_setter;
}

void dump_props(MtDTI* dti, MtObject* object, std::vector<DumpedProp>* dumped_props) {
	__try {
		bool should_delete_object = false;
		if (object == nullptr) {
			object = dti->_newInstance();
			should_delete_object = true;
		}

		MtPropertyList* list = "MtPropertyList"_dti->newInstance<MtPropertyList>();
		object->createProperty(list);

		for (auto prop = list->mpElement; prop != nullptr; prop = prop->mpPrev) {
			DumpedProp dumped_prop = {
				.name = prop->mName,
				.type = prop->mType,
				.attr = prop->mAttr,
				.index = prop->mIndex,
				.owner = std::bit_cast<uintptr_t>(prop->mpOwner)
			};

			if ((prop->mAttr & MtProperty::ATTR_DYNAMIC) == 0) {
				dumped_prop.address = std::bit_cast<uintptr_t>(prop->mpAdr);
				dumped_prop.count = prop->mCount;
			}
			else {
				dumped_prop.getter = std::bit_cast<MemberFunctionPointer>(prop->mpGetter);
				dumped_prop.count_getter = std::bit_cast<MemberFunctionPointer>(prop->mpGetCount);
				dumped_prop.setter = std::bit_cast<MemberFunctionPointer>(prop->mpSetter);
				dumped_prop.count_setter = std::bit_cast<MemberFunctionPointer>(prop->mpSetCount);
			}

			dumped_props->push_back(dumped_prop);
		}

		delete list;
		if (should_delete_object) {
			delete object;
		}
	}
	__except (true) {
		SPDLOG_ERROR("Failed to dump type: {}", dti->mName);
	}
}

std::optional<std::wstring> get_dti_dump_output_file() {
	int num_args = 0;
	LPWSTR * args = CommandLineToArgvW(GetCommandLineW(), &num_args);
	if (args == nullptr) {
		return std::nullopt;
	}

	for (auto i = 0; i < num_args; i++) {
		std::wstring_view arg = args[i];
		if (arg == L"-dump") {
			// TODO: allow user to specify output file
			return L"dti.json";
		}
	}
	
	LocalFree(args);
	return std::nullopt;
}

MtDTI* mtdti_constructor_hook(struct MtDTI* _this, char* name, struct MtDTI* parent, int32_t size, uint32_t arg5, int32_t arg6, int32_t arg7) {
	s_dti_size_map.insert({ std::bit_cast<uintptr_t>(_this), size });
	return s_mtdti_constructor_hook.call<MtDTI*>(_this, name, parent, size, arg5, arg6, arg7);
}

void setup_dti_size_hook() {
	s_mtdti_constructor_hook = safetyhook::create_inline(offsets::mtdti_constructor, mtdti_constructor_hook);
}

void dump_all_dti(MtObject* skeleton_main, std::wstring output_filename) {
	auto output_file = std::ofstream(output_filename);

	std::vector<MtDTI*> blocked_dtis = {
		"nDraw::Scene"_dti,
		"nDraw::IndexBuffer"_dti,
		"nDraw::VertexBuffer"_dti,
		"uNameTagGUI"_dti,
		"uSkyFog"_dti,
		"uSwingModel"_dti,
		"rSoundStreamRequest"_dti,
	};
	std::unordered_map<MtDTI*, MtObject*> existing_instances = {};

	// Use as many existing object instances as we can, since creating systems often causes instability
	std::unique_ptr<MtPropertyList> skeleton_prop_list("MtPropertyList"_dti->newInstance<MtPropertyList>());
	skeleton_main->createProperty(skeleton_prop_list.get());
	for (auto prop = skeleton_prop_list->mpElement; prop != nullptr; prop = prop->mpPrev) {
		if (prop->mType == MtProperty::TYPE_CLASSREF) {
			auto object = prop->getValue<MtObject*>();
			if (object != nullptr) {
				SPDLOG_INFO("Using instance of {} from sSkeletonMain->{}", object->getDTI()->mName, prop->mName);
				existing_instances.insert({ object->getDTI(), object });
			}
		}
		else if (prop->mType == MtProperty::TYPE_CLASS) {
			SPDLOG_WARN("sSkeletonMain has a TYPE_CLASS member, but we're not dumping it!");
		}
	}

	for (auto bucket = 0; bucket < MtDTI::HASH_TABLE_SIZE; bucket++) {
		auto dti = MtDTI::mpHashTable[bucket];
		while (dti != nullptr) {
			bool should_create =
				(dti->mAttr & MtDTI::ATTR_ABSTRACT) == 0
				&& !std::ranges::contains(blocked_dtis, dti);

			// Systems are singletons, and they've already been created by the engine. Setting them up a second time causes instability
			if (should_create) {
				for (auto parent = dti; parent != nullptr; parent = parent->mpParent) {
					if (parent == "cSystem"_dti) {
						should_create = false;
						break;
					}
				}
			}

			MtObject* existing_instance = nullptr;
			if (existing_instances.contains(dti)) {
				existing_instance = existing_instances.at(dti);
;			}

			std::vector<DumpedProp> props;
			if (should_create || existing_instance != nullptr) {
				SPDLOG_TRACE("Dumping {}", dti->mName);
				dump_props(dti, existing_instance, &props);
			}

			nlohmann::ordered_json serialized_info = {};
			serialized_info["name"] = dti->mName;
			serialized_info["address"] = std::bit_cast<uintptr_t>(dti);
			serialized_info["parent_address"] = std::bit_cast<uintptr_t>(dti->mpParent);
			serialized_info["size"] = s_dti_size_map.at(std::bit_cast<uintptr_t>(dti));
			serialized_info["allocator_index"] = std::bit_cast<uint32_t>(dti->mAllocatorIndex);
			serialized_info["attr"] = std::bit_cast<uint32_t>(dti->mAttr);
			serialized_info["id"] = std::bit_cast<uint32_t>(dti->mID);
			serialized_info["props"] = props;

			output_file << serialized_info.dump(4, ' ', false, nlohmann::json::error_handler_t::replace) << std::endl;

			dti = dti->mpLink;
		}
	}
}

#include "module.h"
#include "mt/resource.h"
#include "func.h"

#include <filesystem>
#include <safetyhook.hpp>
#include <spdlog/spdlog.h>
#include <fmt/format.h>

const std::filesystem::path GAME_ROOT_FOLDER = "nativeDX11x64\\";

safetyhook::InlineHook s_rarchive_load_hook;
// this whole implementation is inherently broken:
//	1. resources can reference previously loaded resources in the same archive, making it impossible to patch them
//	2. the refcount check we use to work around this is not threadsafe
// the proper way to do this is to patch resources as they get loaded,
// which either requires patching the load loop in rArchive::load, or
// reimplementing it ourselves.
bool rarchive_load_hook(rArchive* _this, void* stream) {
	if (s_rarchive_load_hook.thiscall<bool>(_this, stream) == false) {
		// we failed to load the archive, don't bother replacing anything
		spdlog::warn("Failed to load archive: {}", _this->mPath);
		return false;
	}
	spdlog::debug("Loaded archive {} with {} resources", _this->mPath, _this->mResourceNum);

	std::filesystem::path patch_root = GAME_ROOT_FOLDER;
	patch_root += fmt::format("{}_patch\\", _this->mPath);
	if (!std::filesystem::exists(patch_root)) {
		return true;
	}

	spdlog::debug("Patching archive {} ({}) with {} resources", _this->mPath, patch_root.string(), _this->mResourceNum);
	for (uint32_t i = 0; i < _this->mResourceNum; i++) {
		cResource* resource = _this->mpResource[i];
		spdlog::trace("{}[{}]: {}.{} [refcount {} @ {}]", _this->mPath, i, resource->mPath, resource->getDTI()->mName, resource->mRefCount, fmt::ptr(resource));

		std::filesystem::path patch_file_path = patch_root;
		// TODO: resource->getExt()
		patch_file_path += fmt::format("{}.{}", resource->mPath, resource->getDTI()->mName);
		if (!std::filesystem::exists(patch_file_path)) {
			continue;
		}

		if (resource->mRefCount != 1) {
			// TODO: figure out how to work around this. probably going to involve parsing archives ourselves :(
			spdlog::warn("Resource {} ({}) in archive {} is referenced by other active resources, refusing to patch it", resource->mPath, resource->getDTI()->mName, _this->mPath);
			continue;
		}

		// grab properties we want to use, since they will be destroyed along with the old resource
		MtDTI* resource_dti = resource->getDTI();
		std::string resource_path = resource->mPath;
		
		resource->release(); // destroy the old resource

		auto patch_file_path_string = patch_file_path.string();
		MtObject* file = "MtFile"_dti->newInstance<MtObject>();
		call<void>(0x1402e6440, file, patch_file_path_string.c_str(), 0x11); // MtFile::MtFile(const char* file, MODE_READ)
		MtStream* stream = "MtFileStream"_dti->newInstance<MtStream>();
		call<void>(0x140338fa0, stream, file); // MtFileStream::MtFileStream(file)
		spdlog::trace("Created stream with dti: {}", stream->getDTI()->mName);

		spdlog::debug("Replacing {} with {} ({})", resource_path, patch_file_path.string(), resource_dti->mName);
		cResource* new_resource = (*sResource::mpInstance)->create(stream, resource_dti, resource_path.c_str(), sResource::QUALITY_NORMAL); // TODO copy over quality
		if (new_resource == nullptr) {
			spdlog::error("Failed to load patched resource {} ({}) in archive {}", resource_path, resource_dti->mName, _this->mPath);
			return false;
		}
		else {
			spdlog::trace("Successfully loaded patched resource: {}", fmt::ptr(new_resource));
			_this->mpResource[i] = new_resource;
		}
		
		// TODO maybe we should wrap these in a unique_ptr, but if we fail to
		// load a resource we're probably fucked anyways, so who cares if we
		// leak these.
		delete stream;
		delete file;
	}
	
	return true;
}

class LooseLoaderModule: public Module {
	virtual ~LooseLoaderModule() {};

	virtual void init() {
		s_rarchive_load_hook = safetyhook::create_inline(0x1403af220, rarchive_load_hook);
	}
};
REGISTER_MODULE(LooseLoaderModule);
#include "module.h"
#include "mt/resource.h"
#include "func.h"

#include <memory>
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
		
		stream->close();
		delete stream;
		delete file;
	}
	
	return true;
}

struct rArchive_HEADER {
	uint32_t magic;
	uint16_t version;
	uint16_t resource_num;
};
static_assert(sizeof(rArchive_HEADER) == 8);

struct rArchive_RESOURCE_INFO {
	char path[128];
	uint32_t type;
	uint32_t datasize;
	uint32_t orgsize: 29;
	uint32_t quality: 3;
	uint32_t offset;
};
static_assert(sizeof(rArchive_RESOURCE_INFO) == 0x90);

struct z_stream_s {
	unsigned char* next_in;
	uint32_t avail_in;
	uint32_t total_in;
	unsigned char* next_out;
	uint32_t avail_out;
	uint32_t total_out;
	char* msg;
	void* state;
	void* (*zalloc)(void*, uint32_t, uint32_t);
	void (*zfree)(void*, void*);
	void* opaque;
	int32_t data_type;
	uint32_t adler;
	uint32_t reserved;
};

struct rArchive_DecompressStream : public MtStream {
	MtStream* mpIn;
	rArchive* mpArc;
	uint32_t mCurOut;
	uint32_t mCurIn;
	uint32_t mCurRead;
	uint32_t mDataSize;
	uint32_t mOrgSize;
	void* mpInBuf[2];
	uint32_t mInBufsize[2];
	uint32_t mMaxLength;
	uint32_t mWbFlag;
	uint32_t mInOffset;
	z_stream_s mZStream;
};
static_assert(sizeof(rArchive_DecompressStream) == 0xb0);

bool rarchive_load_hook_2(rArchive* _this, MtStream* stream) {
	rArchive_HEADER header = {};
	if (stream->read(&header, sizeof(header)) != sizeof(header)) {
		spdlog::error("{}: incomplete header", _this->mPath);
		return false;
	}

	if (header.magic != 0x00435241 || header.version != 7) {
		spdlog::error("{}: invalid magic/version", _this->mPath);
		return false;
	}

	spdlog::trace("{}: magic is {:08x}", _this->mPath, header.magic);
	spdlog::trace("{}: version is {}", _this->mPath, header.version);
	spdlog::trace("{}: resource_num is {}", _this->mPath, header.resource_num);

	// we have to use the MT allocator here because rArchive::~rArchive
	// is responsible for freeing the memory, and it uses the same allocator.
	MtAllocator* rarchive_allocator = MtMemoryAllocator::getAllocator("rArchive"_dti);
	_this->mResourceNum = header.resource_num;
	_this->mpResource = reinterpret_cast<cResource**>(rarchive_allocator->memAlloc(header.resource_num * sizeof(cResource*), 0x10));
	_this->mbCrypted = false;

	auto resource_infos_size = header.resource_num * sizeof(rArchive_RESOURCE_INFO);
	std::vector<rArchive_RESOURCE_INFO> resource_infos{header.resource_num};
	if (stream->read(resource_infos.data(), resource_infos_size) != resource_infos_size) {
		spdlog::error("{}: Incomplete resource list", _this->mPath);
		return false;
	}

	// shoutout to capcom for making newInstance broken
	MtAllocator* decompress_stream_allocator = MtMemoryAllocator::getAllocator("rArchive::DecompressStream"_dti);
	std::unique_ptr<rArchive_DecompressStream> decompress_stream{ reinterpret_cast<rArchive_DecompressStream*>(decompress_stream_allocator->memAlloc(sizeof(rArchive_DecompressStream), 0x10)) };
	call<void>(0x1403aea20, decompress_stream.get(), stream, _this); // rArchive::DecompressStream::DecompressStream

	for (size_t resource_index = 0; resource_index < header.resource_num; resource_index++) {
		auto resource_info = resource_infos[resource_index];

		MtDTI* dti = MtDTI::from(resource_info.type);
		if (dti == nullptr) {
			spdlog::error("{}: invalid DTI for {}: {:08x}", _this->mPath, resource_info.path, resource_info.type);
			return false;
		}
		spdlog::trace("{}[{}]: {} ({}) @ {:08x} sizes {} -> {}",
			_this->mPath, resource_index,
			resource_info.path, dti->mName,
			resource_info.offset, resource_info.datasize, uint32_t(resource_info.orgsize)
		);

		decompress_stream->mDataSize = resource_info.datasize;
		decompress_stream->mInOffset = resource_info.offset;
		decompress_stream->mOrgSize = resource_info.orgsize;
		decompress_stream->mCurOut = 0;

		decompress_stream->mZStream.zalloc = nullptr;
		decompress_stream->mZStream.zfree = nullptr;
		decompress_stream->mZStream.opaque = nullptr;
		decompress_stream->mZStream.next_in = 0;
		decompress_stream->mZStream.avail_in = 0;
		call<void>(0x1409115b0, &decompress_stream->mZStream, "1.2.8", 0x58); // inflateInit

		cResource* new_resource = (*sResource::mpInstance)->create(decompress_stream.get(), dti, resource_info.path, static_cast<sResource::QUALITY>(resource_info.quality));
		if (new_resource == nullptr) {
			spdlog::error("Failed to load patched resource {} ({}) in archive {}", resource_info.path, dti->mName, _this->mPath);
			return false;
		}
		_this->mpResource[resource_index] = new_resource;

		decompress_stream->close();
	}

	return true;
}

class LooseLoaderModule: public Module {
	virtual ~LooseLoaderModule() {};

	virtual void init() {
		s_rarchive_load_hook = safetyhook::create_inline(0x1403af220, rarchive_load_hook_2);
	}
};
REGISTER_MODULE(LooseLoaderModule);
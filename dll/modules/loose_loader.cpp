#include "module.h"
#include "mt/resource.h"
#include "func.h"

#include <memory>
#include <filesystem>
#include <safetyhook.hpp>
#include <spdlog/spdlog.h>
#include <fmt/format.h>

const std::filesystem::path PATCH_ROOT_FOLDER = "patch\\";

safetyhook::InlineHook s_rarchive_load_hook;
bool rarchive_load_hook(rArchive* _this, MtStream* stream) {
	rArchive::HEADER header = {};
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

	auto resource_infos_size = header.resource_num * sizeof(rArchive::RESOURCE_INFO);
	std::vector<rArchive::RESOURCE_INFO> resource_infos{header.resource_num};
	if (stream->read(resource_infos.data(), resource_infos_size) != resource_infos_size) {
		spdlog::error("{}: incomplete resource list", _this->mPath);
		return false;
	}

	// shoutout to capcom for making newInstance broken
	MtAllocator* decompress_stream_allocator = MtMemoryAllocator::getAllocator("rArchive::DecompressStream"_dti);
	std::unique_ptr<rArchive::DecompressStream> decompress_stream{
		reinterpret_cast<rArchive::DecompressStream*>(
			decompress_stream_allocator->memAlloc(sizeof(rArchive::DecompressStream), 0x10)
		)
	};
	call<void>(0x1403aea20, decompress_stream.get(), stream, _this); // rArchive::DecompressStream::DecompressStream

	for (size_t resource_index = 0; resource_index < header.resource_num; resource_index++) {
		auto resource_info = resource_infos[resource_index];
		cResource* resource = nullptr;

		MtDTI* dti = MtDTI::from(resource_info.type);
		if (dti == nullptr) {
			spdlog::error("{}: invalid DTI for {}: {:08x}", _this->mPath, resource_info.path, resource_info.type);
			return false;
		}

		std::filesystem::path patch_path = PATCH_ROOT_FOLDER;
		patch_path += fmt::format("{}.{}", resource_info.path, dti->mName); // TODO: use resource->getExt()
		bool use_patch = std::filesystem::exists(patch_path);
		spdlog::trace("{}[{}]: {} ({}) @ {:08x} sizes {} -> {} | use patch: {}",
			_this->mPath, resource_index,
			resource_info.path, dti->mName,
			resource_info.offset, resource_info.datasize, uint32_t(resource_info.orgsize),
			use_patch
		);

		if (use_patch) {
			auto patch_path_string = patch_path.string();
			spdlog::trace("Loading patch from path: {}", patch_path_string);
			MtObject* file = "MtFile"_dti->newInstance<MtObject>();
			MtStream* loose_file_stream = "MtFileStream"_dti->newInstance<MtStream>();
			call<void>(0x1402e6440, file, patch_path_string.c_str(), 0x11); // MtFile::MtFile(const char* file, MODE_READ)
			call<void>(0x140338fa0, loose_file_stream, file); // MtFileStream::MtFileStream(file)
			
			resource = (*sResource::mpInstance)->create(loose_file_stream, dti, resource_info.path, static_cast<sResource::QUALITY>(resource_info.quality));
			
			loose_file_stream->close();
			delete loose_file_stream;
			delete file;
		}
		else {
			// reset the decompression stream to point to the next resource, since we reuse the same instance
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

			resource = (*sResource::mpInstance)->create(decompress_stream.get(), dti, resource_info.path, static_cast<sResource::QUALITY>(resource_info.quality));
			
			decompress_stream->close();
		}
		
		if (resource == nullptr) {
			spdlog::error("Failed to load resource {} ({}) in archive {} (patched: {})", resource_info.path, dti->mName, _this->mPath, use_patch);
			return false;
		}
		_this->mpResource[resource_index] = resource;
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
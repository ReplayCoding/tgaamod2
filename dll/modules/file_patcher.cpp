#include "module.h"
#include "mt/resource.h"
#include "func.h"
#include "offsets.h"

#include <unordered_map>
#include <memory>
#include <filesystem>
#include <safetyhook.hpp>
#include <spdlog/spdlog.h>
#include <fmt/format.h>

const std::filesystem::path PATCH_ROOT_FOLDER = std::filesystem::absolute("patch\\");
const std::filesystem::path GAME_ROOT_FOLDER = std::filesystem::absolute("nativeDX11x64\\");
static std::unordered_map<MtDTI*, char const*> s_dti_ext_mapping = {};

void build_dti_ext_mapping(MtDTI* dti) {
	for (; dti != nullptr; dti = dti->mpNext) {
		if (dti->mpChild != nullptr) {
			build_dti_ext_mapping(dti->mpChild);
		}

		if ((dti->mAttr & MtDTI::ATTR_ABSTRACT) != 0) {
			// don't bother trying to create abstract types
			continue;
		}

		auto object = dti->newInstance<cResource>();
		if (object == nullptr) {
			SPDLOG_ERROR("failed to get extension for resource type {}", dti->mName);
			continue;
		}

		auto ext = object->getExt();
		s_dti_ext_mapping.insert({dti, ext});
		SPDLOG_TRACE("extension mapping: {} -> {}", dti->mName, ext);

		delete object;
	}
}

static safetyhook::InlineHook s_rarchive_load_hook;
bool rarchive_load_hook(rArchive* _this, MtStream* stream) {
	std::filesystem::path archive_patch_root = PATCH_ROOT_FOLDER;
	archive_patch_root += std::format("{}.arc\\", _this->mPath);
	auto archive_patch_root_status = std::filesystem::status(archive_patch_root);

	if (!(std::filesystem::exists(archive_patch_root_status) && std::filesystem::is_directory(archive_patch_root_status))) {
		return s_rarchive_load_hook.thiscall<bool>(_this, stream);
	}

	rArchive::HEADER header = {};
	if (stream->read(&header, sizeof(header)) != sizeof(header)) {
		SPDLOG_ERROR("{}: incomplete header", _this->mPath);
		return false;
	}

	if (header.magic != 0x00435241 || header.version != 7) {
		SPDLOG_ERROR("{}: invalid magic/version", _this->mPath);
		return false;
	}

	SPDLOG_TRACE("{}: magic is {:08x}", _this->mPath, header.magic);
	SPDLOG_TRACE("{}: version is {}", _this->mPath, header.version);
	SPDLOG_TRACE("{}: resource_num is {}", _this->mPath, header.resource_num);

	// we have to use the MT allocator here because rArchive::~rArchive
	// is responsible for freeing the memory, and it uses the same allocator.
	MtAllocator* rarchive_allocator = MtMemoryAllocator::getAllocator("rArchive"_dti);
	_this->mResourceNum = header.resource_num;
	_this->mpResource = reinterpret_cast<cResource**>(rarchive_allocator->memAlloc(header.resource_num * sizeof(cResource*), 0x10));
	_this->mbCrypted = false;

	uint32_t resource_infos_size = sizeof(rArchive::RESOURCE_INFO) * header.resource_num;
	std::vector<rArchive::RESOURCE_INFO> resource_infos{header.resource_num};
	if (stream->read(resource_infos.data(), resource_infos_size) != resource_infos_size) {
		SPDLOG_ERROR("{}: incomplete resource list", _this->mPath);
		return false;
	}

	// shoutout to capcom for making newInstance broken
	MtAllocator* decompress_stream_allocator = MtMemoryAllocator::getAllocator("rArchive::DecompressStream"_dti);
	std::unique_ptr<rArchive::DecompressStream> decompress_stream{
		reinterpret_cast<rArchive::DecompressStream*>(
			decompress_stream_allocator->memAlloc(sizeof(rArchive::DecompressStream), 0x10)
		)
	};
	call<void>(offsets::rarchive_decompressstream_constructor, decompress_stream.get(), stream, _this); // rArchive::DecompressStream::DecompressStream

	for (size_t resource_index = 0; resource_index < header.resource_num; resource_index++) {
		auto resource_info = resource_infos[resource_index];
		cResource* resource = nullptr;

		MtDTI* dti = MtDTI::from(resource_info.type);
		if (dti == nullptr) {
			SPDLOG_ERROR("{}: invalid DTI for {}: {:08x}", _this->mPath, resource_info.path, resource_info.type);
			return false;
		}

		std::filesystem::path patch_path = archive_patch_root;
		patch_path += fmt::format("{}.{}", resource_info.path, s_dti_ext_mapping.at(dti));
		auto patch_path_string = patch_path.string();
		bool use_patch = std::filesystem::exists(patch_path);
		SPDLOG_TRACE("{}[{}]: {} ({}) | use patch: {} @ {}",
			_this->mPath, resource_index,
			resource_info.path, dti->mName,
			use_patch, patch_path_string
		);

		if (use_patch) {
			SPDLOG_TRACE("Loading patch from path: {}", patch_path_string);
			MtObject* file = "MtFile"_dti->newInstance<MtObject>();
			MtStream* loose_file_stream = "MtFileStream"_dti->newInstance<MtStream>();
			call<void>(offsets::mtfile_constructor, file, patch_path_string.c_str(), 0x11); // MtFile::MtFile(const char* file, MODE_READ)
			call<void>(offsets::mtfilestream_constructor, loose_file_stream, file); // MtFileStream::MtFileStream(file)
			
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
			call<void>(offsets::inflateinit, &decompress_stream->mZStream, "1.2.8", 0x58); // inflateInit

			resource = (*sResource::mpInstance)->create(decompress_stream.get(), dti, resource_info.path, static_cast<sResource::QUALITY>(resource_info.quality));
			
			decompress_stream->close();
		}
		
		if (resource == nullptr) {
			SPDLOG_ERROR("Failed to load resource {} ({}) in archive {} (patched: {})", resource_info.path, dti->mName, _this->mPath, use_patch);
			return false;
		}
		_this->mpResource[resource_index] = resource;
	}

	return true;
}

static safetyhook::InlineHook s_mtfile_open_hook;
uint8_t mtfile_open_hook(MtFile* _this, char const* path_cstr, MtFile::MODE mode) {
	SPDLOG_TRACE("MtFile::open {} {}", path_cstr, static_cast<uint32_t>(mode));
	std::filesystem::path path = std::filesystem::absolute(path_cstr);
	// We don't want to patch files outside of the game dir
	if (path.native().starts_with(GAME_ROOT_FOLDER.native())) {
		auto relative_path = std::filesystem::relative(path, GAME_ROOT_FOLDER);
		auto patch_path = PATCH_ROOT_FOLDER;
		patch_path += relative_path;

		auto patch_file_status = std::filesystem::status(patch_path);
		if (std::filesystem::exists(patch_file_status) && std::filesystem::is_regular_file(patch_file_status)) {
			auto patch_path_string = patch_path.string();
			SPDLOG_DEBUG("Using patched file for loose file {}", relative_path.string());
			return s_mtfile_open_hook.thiscall<uint8_t>(_this, patch_path_string.c_str(), mode);
		}
	}

	return s_mtfile_open_hook.thiscall<uint8_t>(_this, path_cstr, mode);
}

class FilePatcherModule: public Module {
	virtual void init() {
		s_rarchive_load_hook = safetyhook::create_inline(offsets::rarchive_load, rarchive_load_hook);
		s_mtfile_open_hook = safetyhook::create_inline(offsets::mtfile_open, mtfile_open_hook);
	}

	virtual void pre_main() {
		build_dti_ext_mapping("cResource"_dti->mpChild);
	}
};
REGISTER_MODULE(FilePatcherModule);
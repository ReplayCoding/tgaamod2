#include "mt.h"
#include "func.h"

#include <cstdint>

struct cResource : public MtObject {
	uint32_t unk_0;
	char mPath[0x80];
	uint32_t mRefCount;
	uint8_t unk_padding[0x20 - 4];

	virtual void unk_5() = 0;
	virtual char const* getExt() = 0;

	inline void release() {
		call<void>(0x1403a2150, this);
	}
};
static_assert(sizeof(cResource) == 0xb0);

struct sResource: public MtObject {
	enum QUALITY : uint32_t
	{
		QUALITY_LOWEST = 0x0,
		QUALITY_LOW = 0x1,
		QUALITY_NORMAL = 0x2,
		QUALITY_HIGH = 0x3,
		QUALITY_HIGHEST = 0x4
	};

	// TODO: cSystem inheritance
	virtual void unk_5() = 0;
	virtual void unk_6() = 0;
	virtual void unk_7() = 0;
	virtual void unk_8() = 0;
	virtual void unk_9() = 0;
	virtual void unk_10() = 0;
	virtual cResource* create(MtStream*, MtDTI*, char const*, QUALITY) = 0;

	inline static sResource** mpInstance = reinterpret_cast<sResource**>(0x140b88198);
};

struct rArchive : public cResource {
	struct HEADER {
		uint32_t magic;
		uint16_t version;
		uint16_t resource_num;
	};

	struct RESOURCE_INFO {
		char path[128];
		uint32_t type;
		uint32_t datasize;
		uint32_t orgsize : 29;
		uint32_t quality : 3;
		uint32_t offset;
	};

	struct _z_stream_s {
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

	struct DecompressStream : public MtStream {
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
		_z_stream_s mZStream;
	};

	cResource** mpResource;
	uint32_t mResourceNum;
	uint32_t mTotalSize;
	uint32_t mCurrentSize;
	float mElapsedTime;
	uint32_t mbCrypted;
};
static_assert(sizeof(rArchive::HEADER) == 8);
static_assert(sizeof(rArchive::RESOURCE_INFO) == 0x90);
static_assert(sizeof(rArchive::DecompressStream) == 0xb0);
static_assert(sizeof(rArchive) == 0xd0);
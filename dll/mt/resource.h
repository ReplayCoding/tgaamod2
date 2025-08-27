#include "mt.h"
#include "func.h"

#include <cstdint>

struct cResource : public MtObject {
	uint32_t unk_0;
	char mPath[0x80];
	uint32_t mRefCount;
	uint8_t unk_padding[0x20 - 4];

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
	cResource** mpResource;
	uint32_t mResourceNum;
	uint32_t mTotalSize;
	uint32_t mCurrentSize;
	float mElapsedTime;
	uint32_t mbCrypted;
};
static_assert(sizeof(rArchive) == 0xd0);
#pragma once
#include "func.h"
#include "offsets.h"

#include <cstdint>
#include <type_traits>
#include <windows.h>

struct MtAllocator;
struct MtObject;
struct MtDTI;
struct MtProperty;
struct MtPropertyList;
struct MtUI; // debug stuff not in public releases

struct MtObject {
	virtual ~MtObject() = 0;
	virtual MtUI* createUI(MtProperty*) = 0;
	virtual bool isEnableInstance() = 0;
	virtual void createProperty(MtPropertyList*) = 0;
	virtual MtDTI* getDTI() = 0;
};

struct MtProperty {
	static inline const uint16_t ATTR_ARRAY   =  32;
	static inline const uint16_t ATTR_DYNAMIC = 128;

	const char* mName;
	uint32_t mType : 16;
	uint32_t mAttr : 16;
	MtObject* mpOwner;
	union {
		void* mpAdr;
		void (MtObject::* mpGetter)();
		void (MtObject::* mpGetter32)(uint32_t);
		void (MtObject::* mpGetter64)(uint64_t);
	};
	union {
		uint32_t mCount;
		void (MtObject::* mpGetCount)();
	};
	void (MtObject::* mpSetter)();
	void (MtObject::* mpSetCount)();
	uint32_t mIndex;
	MtProperty* mpNext;
	MtProperty* mpPrev;
};
static_assert(sizeof(MtProperty) == 0x50);

struct MtPropertyList : public MtObject {
	MtProperty* mpElement;

	MtProperty* find(const char* name);
};

struct MtDTI {
	enum ATTR : int32_t
	{
		ATTR_ABSTRACT = 0x1,
		ATTR_HIDE = 0x2,
	};

	static MtDTI *mDTI;
	static size_t HASH_TABLE_SIZE;
	static MtDTI **mpHashTable;

	virtual ~MtDTI() = 0;
	virtual MtObject* _newInstance() = 0;
	template <typename T>
	requires std::is_base_of_v<MtObject, T>
	T* newInstance() {
		return reinterpret_cast<T*>(this->_newInstance());
	}

	static MtDTI* from(const char* name);
	static MtDTI* from(uint32_t crc);

	const char *mName;
	MtDTI *mpNext;
	MtDTI *mpChild;
	MtDTI *mpParent;
	MtDTI *mpLink;
	uint32_t mSize: 23;
	uint32_t mAllocatorIndex: 6;
	uint32_t mAttr: 3;
	unsigned int mID;
};

inline MtDTI* operator ""_dti(const char* name, size_t) {
	return MtDTI::from(name);
}

struct MtAllocator : public MtObject {
	enum TYPE : int32_t {
		TYPE_VIRTUAL = 0x0000,
		TYPE_VIRTUAL64KB = 0x0001,
		TYPE_PHYSICAL = 0x0002,
		TYPE_PHYSICAL64KB = 0x0003,
		TYPE_PHYSICAL16MB = 0x0004,
		TYPE_DEVELOP = 0x0005,
		TYPE_CACHE = 0x0006,
		TYPE_SHARED = 0x0007,
		TYPE_UNKNOWN = 0xffff,
	};

	virtual void initializeAllocator(const char*, MtAllocator::TYPE, uint32_t, uint16_t) = 0;
	virtual void* memAlloc(uint32_t, uint32_t, uint32_t, uint32_t) = 0;
	virtual void* memAlloc(uint32_t, uint32_t, uint32_t) = 0;
	virtual void* memAlloc(uint32_t, uint32_t) = 0;
	virtual void* memAllocTail(uint32_t, uint32_t, uint32_t, uint32_t) = 0;
	virtual void* memAllocTail(uint32_t, uint32_t, uint32_t) = 0;
	virtual void* memAllocTail(uint32_t, uint32_t) = 0;
	virtual void memFree(void*) = 0;
	virtual uint32_t memSize(void*) = 0;
};

// don't think too hard about it
namespace MtMemoryAllocator {
	inline MtAllocator* getAllocator(MtDTI* dti) {
		return call<MtAllocator*>(offsets::mtallocator_getallocator, dti);
	};
};

struct MtStream : public MtObject {
	enum SEEK_ORIGIN : int32_t
	{
		ORG_BEGIN = 0x0,
		ORG_CURRENT = 0x1,
		ORG_END = 0x2,
	};

	virtual bool isReadable() = 0;
	virtual bool isWritable() = 0;
	virtual bool isSeekable() = 0;
	virtual bool isAsyncReadable() = 0;
	virtual unsigned int getPosition() = 0;
	virtual void close() = 0;
	virtual void flush() = 0;
	virtual unsigned int read(void*, unsigned int) = 0;
	virtual unsigned int readAsync(void*, unsigned int) = 0;
	virtual void readWait() = 0;
	virtual bool isAsyncReading() = 0;
	virtual unsigned int write(const void*, unsigned int) = 0;
	virtual void setLength(unsigned int) = 0;
	virtual unsigned int getLength() = 0;
	virtual unsigned int seek(int, MtStream::SEEK_ORIGIN) = 0;
	virtual void skip(unsigned int) = 0;
	virtual bool isAsyncOperationSucceeded() = 0;
};

struct MtFile: public MtObject {
	enum MODE : int32_t {
		MODE_UNDEFINED = 0x0010,
		MODE_READ = 0x0011,
		MODE_READ_ASYNC = 0x0012,
		MODE_WRITE = 0x0013,
		MODE_WRITE_APPEND = 0x0014,
		MODE_READ_WRITE = 0x0015,
		MODE_READ_WRITE_APPEND = 0x0016,
	};
};

namespace MtCRC {
	inline uint32_t getCRC(const char* string, uint32_t init = 0xFFFFFFFF) {
		return call<uint32_t>(offsets::mtcrc_getcrc, string, init);
	}
}

struct MtCriticalSection {
	CRITICAL_SECTION mCSection;

	inline void lock() { EnterCriticalSection(&mCSection); };
	inline void unlock() { LeaveCriticalSection(&mCSection); };
};

struct MtVector3 {
	float x, y, z, pad_;
};

struct MtRect {
	int l, t, r, b;
};
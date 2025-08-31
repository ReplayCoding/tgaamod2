#pragma once
#include <cstdint>
#include <type_traits>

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
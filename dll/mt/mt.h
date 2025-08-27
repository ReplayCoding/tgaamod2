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

class MtStream: public MtObject {};
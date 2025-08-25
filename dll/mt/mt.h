#pragma once
#include <cstdint>

struct MtObject;
struct MtDTI;
struct MtProperty;
struct MtPropertyList;
struct MtUI; // debug stuff not in public releases

struct MtObject {
	virtual ~MtObject();
	virtual MtUI* createUI(MtProperty*);
	virtual bool isEnableInstance();
	virtual void createProperty(MtPropertyList*);
	virtual const MtDTI* getDTI();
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

	virtual ~MtDTI();
	virtual MtObject* newInstance();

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
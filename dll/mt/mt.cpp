#include "mt.h"
#include "offsets.h"

#include <iterator>
#include <string>

MtDTI* MtDTI::mDTI = reinterpret_cast<MtDTI*>(offsets::mtdti_mtdti);
size_t MtDTI::HASH_TABLE_SIZE = 0x100;
MtDTI** MtDTI::mpHashTable = reinterpret_cast<MtDTI**>(offsets::mtdti_mphashtable);
const uint32_t DTI_CRC_MASK = 0x7FFFFFFF;

MtDTI* MtDTI::from(const char* name) {
	auto crc = MtCRC::getCRC(name) & DTI_CRC_MASK;
	return MtDTI::from(crc);
}

MtDTI* MtDTI::from(uint32_t crc) {
	MtDTI* bucket = MtDTI::mpHashTable[crc & 0xFF];
	while (bucket != nullptr) {
		if ((bucket->mID & DTI_CRC_MASK) == crc) {
			return bucket;
		}

		bucket = bucket->mpLink;
	}

	return nullptr;
}

MtProperty* MtPropertyList::find(const char* name) {
	auto prop = this->mpElement;
	while (prop != nullptr) {
		if (strcmp(prop->mName, name) == 0) {
			return prop;
		}

		prop = prop->mpPrev;
	}

	return nullptr;
}
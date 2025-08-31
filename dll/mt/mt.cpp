#include "mt.h"

#include <iterator>
#include <string>

MtDTI* MtDTI::mDTI = reinterpret_cast<MtDTI*>(0x140ac0870);
size_t MtDTI::HASH_TABLE_SIZE = 0x100;
MtDTI** MtDTI::mpHashTable = reinterpret_cast<MtDTI**>(0x140ae6730);

MtDTI* MtDTI::from(const char* name) {
	// TODO: calculate bucket index from crc
	for (size_t i = 0; i < MtDTI::HASH_TABLE_SIZE; i++) {
		MtDTI* bucket = MtDTI::mpHashTable[i];
		while (bucket != nullptr) {
			if (strcmp(bucket->mName, name) == 0) {
				return bucket;
			}

			bucket = bucket->mpLink;
		}
	};

	return nullptr;
}

MtDTI* MtDTI::from(uint32_t crc) {
	MtDTI* bucket = MtDTI::mpHashTable[crc & 0xFF];
	while (bucket != nullptr) {
		if ((bucket->mID & 0x7FFFFFFF) == crc) {
			return bucket;
		}

		bucket = bucket->mpLink;
	}

	return nullptr;
}
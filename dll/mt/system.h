#pragma once

#include "mt/mt.h"

struct cSystem : public MtObject {
	virtual void reset() = 0;
	virtual void move() = 0;
	virtual void createMenu(MtPropertyList&) = 0;
	virtual void applyWorldOffset(const MtVector3&, const MtVector3&) = 0;

	MtCriticalSection mCS;
	uint8_t mThreadSafe;
};
static_assert(sizeof(cSystem) == 0x38);
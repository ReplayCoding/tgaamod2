#pragma once

#include "mt/mt.h"
#include "mt/system.h"

#include <dxgi.h>

struct sRender : public cSystem {
	struct DISPLAY {
		HWND hWnd;
		IDXGIOutput* pOutput;
		IDXGISwapChain* pSwapChain;
		MtObject* pRTView; // nDraw::RenderTargetView
		MtRect rect;
	};

	static inline sRender** mpInstance = reinterpret_cast<sRender**>(offsets::srender_mpinstance);
	
	char _pad[0x892E60];
	DISPLAY mDisplay[2];
	char _pad2[16];
	MtCriticalSection mRenderCS;
};
static_assert(sizeof(sRender::DISPLAY) == 0x30);
static_assert(offsetof(sRender, mDisplay) == 0x892e98);
static_assert(offsetof(sRender, mRenderCS) == 0x892f08);
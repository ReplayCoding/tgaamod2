#include "module.h"
#include "mt/render.h"
#include "offsets.h"

#include <safetyhook.hpp>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <spdlog/spdlog.h>
#include <d3d11.h>
#include <dxgi.h>

// why isn't this just in the header...
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);                // Use ImGui::GetCurrentContext()

static safetyhook::InlineHook s_skeyboard_update_state_hook = {};
static safetyhook::InlineHook s_smouse_update_state_hook = {};
static WNDPROC s_old_wndproc = nullptr;

static safetyhook::VmtHook s_swapchain_vmt = {};
static safetyhook::VmHook s_present_hook = {};
static safetyhook::VmHook s_resize_buffers_hook = {};

static sRender::DISPLAY* s_display = nullptr;
static ID3D11DeviceContext* s_device_context = nullptr;
static ID3D11RenderTargetView* s_render_target_view = nullptr;
static bool s_draw_menu = false;
#ifdef IS_DEBUG
static bool s_draw_overlay = true;
#else
static bool s_draw_overlay = false;
#endif

ID3D11Device* get_device_from_display(sRender::DISPLAY* display) {
	ID3D11Device* device = nullptr;
	display->pSwapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&device));
	return device;
}

void create_render_target(IDXGISwapChain* swapchain, ID3D11Device* device)
{
	ID3D11Texture2D* back_buffer = nullptr;
	swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back_buffer));
	if (back_buffer == nullptr) {
		SPDLOG_ERROR("Failed to get backbuffer");
		return;
	}

	device->CreateRenderTargetView(back_buffer, NULL, &s_render_target_view);
	back_buffer->Release();
}

void skeyboard_update_state_hook(MtObject* _this, void* state) {
	if (!ImGui::GetIO().WantCaptureKeyboard) {
		return s_skeyboard_update_state_hook.thiscall<void>(_this, state);
	}
}

void smouse_update_state_hook(MtObject* _this, void* state) {
	if (!ImGui::GetIO().WantCaptureMouse) {
		return s_smouse_update_state_hook.thiscall<void>(_this, state);
	}
}

HRESULT STDMETHODCALLTYPE present_hook(IDXGISwapChain* _this, UINT SyncInterval, UINT Flags) {
	{
		auto guard = std::lock_guard((*sRender::mpInstance)->mRenderCS);

		ImGui_ImplDX11_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();

		if (s_draw_overlay) {
			ImGui::SetNextWindowPos(ImVec2(0, 0));
			ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
			auto window_flags =
				ImGuiWindowFlags_NoBackground |
				ImGuiWindowFlags_NoNav |
				ImGuiWindowFlags_NoDecoration |
				ImGuiWindowFlags_NoInputs |
				ImGuiWindowFlags_NoFocusOnAppearing;
			ImGui::Begin("Overlay", nullptr, window_flags);
			for (Module* module = Module::g_modules; module != nullptr; module = module->m_next) {
				module->draw_overlay();
			}
			ImGui::End();
		}

		if (s_draw_menu) {
			ImGui::Begin("Debug Menu");
			for (Module* module = Module::g_modules; module != nullptr; module = module->m_next) {
				if (auto menu = dynamic_cast<ModuleMenu*>(module)) {
					if (ImGui::CollapsingHeader(module->m_name)) {
						ImGui::BeginChild(module->m_name, ImVec2(0, 0), ImGuiChildFlags_Borders);
						menu->draw_menu();
						ImGui::EndChild();
					}
				}

			}
			ImGui::End();
		}

		ImGui::Render();
		s_device_context->OMSetRenderTargets(1, &s_render_target_view, nullptr);
		ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
	}

	return s_present_hook.thiscall<HRESULT>(_this, SyncInterval, Flags);
};

HRESULT STDMETHODCALLTYPE resize_buffers_hook(IDXGISwapChain* _this, UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags) {
	SPDLOG_DEBUG("ResizeBuffers");

	if (s_render_target_view != nullptr) {
		auto guard = std::lock_guard((*sRender::mpInstance)->mRenderCS);
		s_render_target_view->Release();
		s_render_target_view = nullptr;
	}

	auto result = s_resize_buffers_hook.thiscall<HRESULT>(_this, BufferCount, Width, Height, NewFormat, SwapChainFlags);

	auto guard = std::lock_guard((*sRender::mpInstance)->mRenderCS);
	create_render_target(s_display->pSwapChain, get_device_from_display(s_display));

	return result;
};

LRESULT wndproc_hook(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
	if (uMsg == WM_KEYDOWN && wParam == VK_INSERT) {
		s_draw_menu = !s_draw_menu;
		return TRUE;
	}

	if (ImGui_ImplWin32_WndProcHandler(hwnd, uMsg, wParam, lParam) == TRUE)
	{
		return TRUE;
	}
	
	return CallWindowProc(s_old_wndproc, hwnd, uMsg, wParam, lParam);
}

void initialize_imgui(sRender::DISPLAY* display) {
	auto device = get_device_from_display(display);
	device->GetImmediateContext(&s_device_context);
	create_render_target(display->pSwapChain, device);

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGui::StyleColorsDark();
	ImGui_ImplWin32_Init(display->hWnd);
	ImGui_ImplDX11_Init(device, s_device_context);

	s_old_wndproc = reinterpret_cast<WNDPROC>(SetWindowLongPtr(display->hWnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(wndproc_hook)));
}

class OverlayModule : public Module, public ModuleMenu {
	virtual void pre_game_loop(MtObject*) {
		s_display = &(*sRender::mpInstance)->mDisplay[0];
		initialize_imgui(s_display);
		s_swapchain_vmt = safetyhook::create_vmt(s_display->pSwapChain);
		s_present_hook = safetyhook::create_vm(s_swapchain_vmt, 8, present_hook);
		s_resize_buffers_hook = safetyhook::create_vm(s_swapchain_vmt, 13, resize_buffers_hook);

		s_skeyboard_update_state_hook = safetyhook::create_inline(offsets::skeyboard_update_state, skeyboard_update_state_hook);
		s_smouse_update_state_hook = safetyhook::create_inline(offsets::smouse_update_state, smouse_update_state_hook);
	}
	
	virtual void draw_menu() {
		ImGui::Checkbox("Draw overlay", &s_draw_overlay);
	}
};
REGISTER_MODULE(OverlayModule)
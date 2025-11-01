#include "mt/mt.h"
#include "module.h"
#include "offsets.h"
#include "dti_dump.h"

#include <windows.h>
#include <psapi.h>
#include <string>
#include <string_view>
#include <ranges>
#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <safetyhook.hpp>

static safetyhook::InlineHook s_get_system_time_as_file_time_hook;
static safetyhook::InlineHook s_main_hook;
static safetyhook::InlineHook s_sskeletonmain_constructor_hook;

static std::optional<std::wstring> s_dti_dump_path = std::nullopt;

int main_hook(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    SPDLOG_INFO("DTI sanity check: rArchive name is {}", "rArchive"_dti->mName);

    for (Module* module = Module::g_modules; module != nullptr; module = module->m_next) {
        module->pre_main();
    }

    return s_main_hook.call<int>(hInstance, hPrevInstance, pCmdLine, nCmdShow);
}

MtObject* sskeletonmain_constructor_hook(MtObject* _this) {
    s_sskeletonmain_constructor_hook.call<void>(_this);
    SPDLOG_INFO("sMain type is: {}", _this->getDTI()->mName);

    if (s_dti_dump_path.has_value()) {
        dump_all_dti(_this, s_dti_dump_path.value());
        // The process is trashed, so don't even try to continue
        MessageBoxA(NULL, "Finished dumping DTI. The process will now exit", "Finished", MB_OK | MB_TOPMOST | MB_TASKMODAL);
        ExitProcess(0);
    }
    
    for (Module* module = Module::g_modules; module != nullptr; module = module->m_next) {
        module->pre_game_loop(_this);
    }

    return _this;
}

void get_system_time_as_file_time_hook(LPFILETIME lpSystemTimeAsFileTime)
{
    s_get_system_time_as_file_time_hook.call<void>(lpSystemTimeAsFileTime);
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) != 0x140914752) {
        return;
    }
    if (!s_get_system_time_as_file_time_hook.disable().has_value()) {
        SPDLOG_ERROR("Failed to disable GetSystemTimeAsFileTime hook, refusing to setup modules");
        return;
    };

    for (Module* module = Module::g_modules; module != nullptr; module = module->m_next) {
        module->init();
    }

    if (s_dti_dump_path.has_value()) {
        setup_dti_size_hook();
    }

    s_sskeletonmain_constructor_hook = safetyhook::create_inline(offsets::sskeletonmain_constructor, sskeletonmain_constructor_hook);
    s_main_hook = safetyhook::create_inline(offsets::main, main_hook);
}

void reset_security_cookie(uintptr_t module_base_address) {
    const uint64_t DEFAULT_SECURITY_COOKIE = 0x2b992ddfa232;
    auto dos_header = reinterpret_cast<IMAGE_DOS_HEADER*>(module_base_address);
    auto nt_header = reinterpret_cast<IMAGE_NT_HEADERS*>(module_base_address + dos_header->e_lfanew);
    
    if (nt_header->OptionalHeader.NumberOfRvaAndSizes < IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG) {
        SPDLOG_ERROR("No load config in PE header");
        return;
    }
    auto dir_info = nt_header->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG];
    auto dir = reinterpret_cast<IMAGE_LOAD_CONFIG_DIRECTORY*>(module_base_address + dir_info.VirtualAddress);

    auto security_cookie = reinterpret_cast<uint64_t*>(dir->SecurityCookie);
    *security_cookie = DEFAULT_SECURITY_COOKIE;
}

void setup_logging()
{
    auto file_sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>("tgaamod2.log", true);

#ifdef IS_DEBUG
    AllocConsole();
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    auto sink = std::make_shared<spdlog::logger>("tgaamod2", spdlog::sinks_init_list { console_sink, file_sink });
#else
    auto sink = std::make_shared<spdlog::logger>("tgaamod2", file_sink);
#endif
    spdlog::set_default_logger(sink);

    spdlog::set_level(spdlog::level::debug);
}

void on_dll_attach()
{
    setup_logging();
#ifdef IS_DEBUG
    SPDLOG_WARN("This is a debug build");
#endif

    // GetSystemTimeAsFileTime is called by __security_init_cookie before
    // anything else is called, so we can hook it to run befor any
    // application code, while bypassing any steamstub related issues.
    // See https://github.com/Fexty12573/SharpPluginLoader/blob/2b561667/mhw-cs-plugin-loader/Preloader.cpp for reference
    MODULEINFO main_module_info = {};
    if (GetModuleInformation(GetCurrentProcess(), GetModuleHandle(NULL), &main_module_info, sizeof(main_module_info)) == FALSE) {
        SPDLOG_ERROR("Failed to get main module info: {}", GetLastError());
        return;
    }

    s_dti_dump_path = get_dti_dump_output_file();

    // if we don't reset this, __security_init_cookie will skip over calling GetSystemTimeAsFileTime
    reset_security_cookie(reinterpret_cast<uintptr_t>(main_module_info.lpBaseOfDll));
    s_get_system_time_as_file_time_hook = safetyhook::create_inline(GetSystemTimeAsFileTime, get_system_time_as_file_time_hook);
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved)
{
    switch (fdwReason)
    {
    case DLL_PROCESS_ATTACH:
    {
        on_dll_attach();
        break;
    }
    default:
    {
        break;
    }
    }

    return true;
}

extern "C"
__declspec(dllexport)
HRESULT WINAPI DirectInput8Create(
    HINSTANCE hinst,
    DWORD dwVersion,
    REFIID riidltf,
    LPVOID* ppvOut,
    LPUNKNOWN punkOuter
) {
    static HMODULE s_dinput8_module = nullptr;
    if (!s_dinput8_module) {
        wchar_t system_dir[MAX_PATH] = {};
        if (GetSystemDirectoryW(system_dir, MAX_PATH) == 0) {
            SPDLOG_ERROR("Failed to get system folder: {}", GetLastError());
            return E_FAIL;
        }
        std::wstring real_dinput8_path = std::wstring(system_dir) + L"\\dinput8.dll";
        s_dinput8_module = LoadLibraryW(real_dinput8_path.c_str());
        if (s_dinput8_module == nullptr) {
            SPDLOG_ERROR("Failed to load real dinput8.dll: {}", GetLastError());
            return E_FAIL;
        }
    }

    using DirectInput8CreateFuncPtr = HRESULT(*)(
        HINSTANCE hinst,
        DWORD dwVersion,
        REFIID riidltf,
        LPVOID* ppvOut,
        LPUNKNOWN punkOuter
    );
    auto dinput8_create = reinterpret_cast<DirectInput8CreateFuncPtr>(GetProcAddress(s_dinput8_module, "DirectInput8Create"));
    if (dinput8_create == nullptr) {
        SPDLOG_ERROR("Failed to get DirectInput8Create from real dinput8.dll: {}", GetLastError());
        return E_FAIL;
    }

    return dinput8_create(hinst, dwVersion, riidltf, ppvOut, punkOuter);
}
#include "mt/mt.h"
#include "module.h"

#include <windows.h>
#include <psapi.h>
#include <string>
#include <spdlog/spdlog.h>
#include <safetyhook.hpp>

static safetyhook::InlineHook s_main_hook;
int main_hook_impl(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    SPDLOG_INFO("DTI sanity check: rArchive name is {}", "rArchive"_dti->mName);

    for (Module* module = Module::g_modules; module != nullptr; module = module->m_next) {
        module->pre_main();
    }
    return s_main_hook.call<int>(hInstance, hPrevInstance, pCmdLine, nCmdShow);
}

static safetyhook::InlineHook s_get_system_time_as_file_time_hook;
void get_system_time_as_file_time_hook_impl(LPFILETIME lpSystemTimeAsFileTime)
{
    s_get_system_time_as_file_time_hook.call<void>(lpSystemTimeAsFileTime);
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) != 0x140914752) {
        return;
    }
    if (!s_get_system_time_as_file_time_hook.disable().has_value()) {
        spdlog::error("Failed to disable GetSystemTimeAsFileTime hook, refusing to setup modules");
        return;
    };

    for (Module* module = Module::g_modules; module != nullptr; module = module->m_next) {
        module->init();
    }
    s_main_hook = safetyhook::create_inline(0x140056400, main_hook_impl);
}

void reset_security_cookie(uintptr_t module_base_address) {
    auto dos_header = reinterpret_cast<IMAGE_DOS_HEADER*>(module_base_address);
    auto nt_header = reinterpret_cast<IMAGE_NT_HEADERS*>(module_base_address + dos_header->e_lfanew);
    
    if (nt_header->OptionalHeader.NumberOfRvaAndSizes < IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG) {
        SPDLOG_ERROR("No load config in PE header");
        return;
    }
    auto dir_info = nt_header->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG];
    auto dir = reinterpret_cast<IMAGE_LOAD_CONFIG_DIRECTORY*>(module_base_address + dir_info.VirtualAddress);

    auto security_cookie = reinterpret_cast<uint64_t*>(dir->SecurityCookie);
    *security_cookie = 0x2b992ddfa232;
}

static safetyhook::InlineHook s_get_environment_variable_a_hook;
DWORD get_environment_variable_a_hook_hook_impl(LPCSTR lpName, LPSTR lpBuffer, DWORD nSize) {
    if (strcmp(lpName, "SteamAppId") == 0) {
        const auto APPID = "1158850";
        if (lpBuffer != nullptr) {
            strncpy(lpBuffer, APPID, nSize);
        }

        return strlen(APPID);
    }

    return s_get_environment_variable_a_hook.call<DWORD>(lpName, lpBuffer, nSize);
}

void setup_logging()
{
    AttachConsole(ATTACH_PARENT_PROCESS);
    spdlog::set_level(spdlog::level::trace);
}

void on_dll_attach()
{
    setup_logging();
    SPDLOG_INFO("Injected");
#ifdef IS_DEBUG
    SPDLOG_WARN("This is a debug build");
#endif

    PWSTR thread_desc_ptr = NULL;
    HRESULT hr = GetThreadDescription(GetCurrentThread(), &thread_desc_ptr);
    if (FAILED(hr))
    {
        SPDLOG_ERROR("Couldn't get thread description: " + std::to_string(hr));
        return;
    }

    std::wstring thread_desc = std::wstring(thread_desc_ptr);
    LocalFree(thread_desc_ptr);
    int main_thread_id = std::stoi(thread_desc);
    SPDLOG_INFO("Main thread is: {}", main_thread_id);
    SPDLOG_INFO("Commandline is: {}", GetCommandLineA());

    // GetSystemTimeAsFileTime is called by __security_init_cookie before
    // anything else is called, so we can hook it to run befor any
    // application code, while bypassing any steamstub related issues.
    // See https://github.com/Fexty12573/SharpPluginLoader/blob/2b561667/mhw-cs-plugin-loader/Preloader.cpp for reference
    MODULEINFO main_module_info = {};
    if (GetModuleInformation(GetCurrentProcess(), GetModuleHandle(NULL), &main_module_info, sizeof(main_module_info)) == FALSE) {
        SPDLOG_ERROR("Failed to get main module info: {}", GetLastError());
        return;
    }
    SPDLOG_INFO("Main module base: {}", fmt::ptr(main_module_info.lpBaseOfDll));
    // if we don't reset this, __security_init_cookie will skip over calling GetSystemTimeAsFileTime
    reset_security_cookie(reinterpret_cast<uintptr_t>(main_module_info.lpBaseOfDll));
    s_get_system_time_as_file_time_hook = safetyhook::create_inline(GetSystemTimeAsFileTime, get_system_time_as_file_time_hook_impl);
    
    // trick the steamclient dll into thinking it's been launched from steam
    s_get_environment_variable_a_hook = safetyhook::create_inline(GetEnvironmentVariableA, get_environment_variable_a_hook_hook_impl);

    HANDLE main_thread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, main_thread_id);
    ResumeThread(main_thread);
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
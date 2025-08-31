#include "mt/mt.h"
#include "module.h"

#include <windows.h>
#include <string>
#include <spdlog/spdlog.h>
#include <safetyhook.hpp>

static safetyhook::InlineHook s_main_hook;
int main_hook(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    spdlog::info("DTI sanity check: rArchive name is {}", "rArchive"_dti->mName);

    for (Module* module = Module::g_modules; module != nullptr; module = module->m_next) {
        module->pre_main();
    }
    return s_main_hook.call<int>(hInstance, hPrevInstance, pCmdLine, nCmdShow);
}

void setup_logging()
{
    AttachConsole(ATTACH_PARENT_PROCESS);
    spdlog::set_level(spdlog::level::trace);
}

void on_dll_attach()
{
    setup_logging();
    spdlog::info("Injected!");

    PWSTR thread_desc_ptr = NULL;
    HRESULT hr = GetThreadDescription(GetCurrentThread(), &thread_desc_ptr);
    if (FAILED(hr))
    {
        std::string msg = "Couldn't get thread description: " + std::to_string(hr);
        MessageBoxA(NULL, msg.c_str(), NULL, MB_OK);

        ExitProcess(1);
    }

    std::wstring thread_desc = std::wstring(thread_desc_ptr);
    LocalFree(thread_desc_ptr);

    int main_thread_id = std::stoi(thread_desc);
    spdlog::info("Main thread is: {}", main_thread_id);
    spdlog::info("Commandline is: {}", GetCommandLineA());

    for (Module* module = Module::g_modules; module != nullptr; module = module->m_next) {
        module->init();
    }

    s_main_hook = safetyhook::create_inline(0x140056400, main_hook);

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
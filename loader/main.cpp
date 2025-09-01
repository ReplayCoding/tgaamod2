#include <windows.h>
#include <string>
#include <cstdio>
#include <spdlog/spdlog.h>
#include <filesystem>

bool inject_dll_to_process(const char *dll_to_inject, HANDLE process, HANDLE main_thread)
{
    HMODULE kernel32_lib = LoadLibraryA("kernel32.dll");
    // Apparently kernel32.dll should have the same base address across different processes, so this will work fine.
    LPVOID address_of_LoadLibraryA = GetProcAddress(kernel32_lib, "LoadLibraryA");

    LPVOID remote_dll_name = VirtualAllocEx(process, nullptr, strlen(dll_to_inject) + 1, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (remote_dll_name == NULL)
    {
        spdlog::error("Couldn't allocate DLL name string in remote process: {}", GetLastError());
        return false;
    }

    if (WriteProcessMemory(process, remote_dll_name, dll_to_inject, strlen(dll_to_inject) + 1, NULL) == 0)
    {
        spdlog::error("Couldn't write DLL name string to remote process: {}", GetLastError());
        return false;
    };

    HANDLE remote_thread = CreateRemoteThread(process, nullptr, 0, static_cast<LPTHREAD_START_ROUTINE>(address_of_LoadLibraryA), remote_dll_name, CREATE_SUSPENDED, nullptr);
    if (remote_thread == NULL)
    {
        spdlog::error("Couldn't create thread in remote process: {}", GetLastError());
        return false;
    }

    // Pass in the main thread id, so the DLL can resume it after setup
    DWORD remote_main_thread_id = GetThreadId(main_thread);
    std::wstring remote_thread_description = std::to_wstring(remote_main_thread_id);
    HRESULT hr = SetThreadDescription(remote_thread, remote_thread_description.c_str());
    if (FAILED(hr))
    {
        spdlog::error("Couldn't set remote thread description: {}", hr);
        return false;
    }

    if (ResumeThread(remote_thread) == -1)
    {
        spdlog::error("Couldn't resume remote thread: {}", GetLastError());
        return false;
    };
    
    return true;
}

std::filesystem::path get_executable_path() {
    char buffer[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, buffer, sizeof(buffer)) == 0) {
        spdlog::error("Failed to get executable dir: {}", GetLastError());
        return "";
    };

    return buffer;
}

int main()
{
    STARTUPINFOA startup_info = {0};
    PROCESS_INFORMATION process_info = {0};

    std::filesystem::path game_cwd = get_executable_path().parent_path();
    std::filesystem::path game_binary = "TGAAC.exe.unpacked.exe";
    std::string game_cmdline = game_binary.string();

    std::filesystem::path dll_path = game_cwd;
    dll_path += "\\tgaamod2.dll";

    auto game_binary_string = game_binary.string();
    auto game_cwd_string = game_cwd.string();
    std::string dll_path_string = dll_path.string();
    if (!CreateProcessA(game_binary_string.c_str(), game_cmdline.data(), 0, 0, FALSE, CREATE_SUSPENDED, nullptr, game_cwd_string.c_str(), &startup_info, &process_info))
    {
        spdlog::error("Failed to create process!");
        return 1;
    };

    spdlog::info("Created process: {}", process_info.dwProcessId);
    spdlog::info("Process launch event [pid: {}, tid: {}]", process_info.dwProcessId, process_info.dwThreadId);
    
    spdlog::info("Loading dll: {}", dll_path_string);
    if (!inject_dll_to_process(dll_path_string.c_str(), process_info.hProcess, process_info.hThread))
    {
        spdlog::error("Failed to inject DLL into process, killing");
        TerminateProcess(process_info.hProcess, 0);
    };

    WaitForSingleObject(process_info.hProcess, INFINITE);

    return 0;
}
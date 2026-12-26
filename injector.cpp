// Saad Injector - loads SaadClient.dll into your own running Minecraft
#include <windows.h>
#include <tlhelp32.h>
#include <iostream>
#include <string>

static DWORD findMinecraft() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W e{ sizeof(e) };
    DWORD pid = 0;
    if (Process32FirstW(snap, &e)) do {
        if (_wcsicmp(e.szExeFile, L"Minecraft.Windows.exe") == 0) pid = e.th32ProcessID;
    } while (!pid && Process32NextW(snap, &e));
    CloseHandle(snap);
    return pid;
}

static int finish(const char* text, int code) {
    std::cout << text << "\nPress Enter to close.";
    std::cin.get();
    return code;
}

int main() {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dll(exe);
    dll = dll.substr(0, dll.find_last_of(L'\\') + 1) + L"SaadClient.dll";
    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES)
        return finish("SaadClient.dll must be next to the injector.", 1);

    DWORD pid = findMinecraft();
    if (!pid) return finish("Start Minecraft first.", 1);

    HANDLE proc = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!proc) return finish("Could not open Minecraft. Try running as administrator.", 1);

    size_t bytes = (dll.size() + 1) * sizeof(wchar_t);
    void* mem = VirtualAllocEx(proc, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    bool ok = mem && WriteProcessMemory(proc, mem, dll.c_str(), bytes, nullptr);
    DWORD loaded = 0;
    if (ok) {
        auto load = (LPTHREAD_START_ROUTINE)GetProcAddress(
            GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
        HANDLE t = CreateRemoteThread(proc, nullptr, 0, load, mem, 0, nullptr);
        if (t) {
            WaitForSingleObject(t, 10000);
            GetExitCodeThread(t, &loaded);
            CloseHandle(t);
        }
    }
    if (mem) VirtualFreeEx(proc, mem, 0, MEM_RELEASE);
    CloseHandle(proc);
    return loaded ? finish("Saad Client injected!", 0) : finish("Injection failed.", 1);
}

#include "native/process_support.h"

#ifndef PROBE_SELF_TEST
static int probe(void)
{
    PROCESSENTRY32W item;
    DWORD pid = 0;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        printf("Process snapshot failed: Win32 error %lu\n", GetLastError());
        return 1;
    }
    item.dwSize = sizeof(item);
    if (Process32FirstW(snapshot, &item)) do {
        if (lstrcmpiW(item.szExeFile, L"forzahorizon6.exe") == 0) {
            if (pid) {
                CloseHandle(snapshot);
                puts("Multiple game processes found; close extra instances.");
                return 1;
            }
            pid = item.th32ProcessID;
        }
    } while (Process32NextW(snapshot, &item));
    CloseHandle(snapshot);
    if (!pid) {
        puts("Game not found in this Wine/Proton prefix.");
        return 2;
    }

    MODULEENTRY32W module;
    snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (snapshot == INVALID_HANDLE_VALUE) {
        printf("Module snapshot failed: Win32 error %lu\n", GetLastError());
        return 1;
    }
    module.dwSize = sizeof(module);
    BOOL found = FALSE;
    if (Module32FirstW(snapshot, &module)) do {
        if (lstrcmpiW(module.szModule, L"forzahorizon6.exe") == 0) { found = TRUE; break; }
    } while (Module32NextW(snapshot, &module));
    CloseHandle(snapshot);
    if (!found) { puts("Game module not found."); return 1; }

    BYTE digest[32];
    if (!hash_file(module.szExePath, digest)) {
        printf("Executable hash failed: Win32 error %lu\n", GetLastError());
        return 1;
    }
    if (memcmp(digest, expected_digest, sizeof(digest))) {
        puts("Executable hash is unsupported; no game memory was read.");
        return 1;
    }
    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!process) { printf("OpenProcess failed: Win32 error %lu\n", GetLastError()); return 1; }
    ULONG_PTR base = (ULONG_PTR)module.modBaseAddr;
    int status = 1;
    BOOL debugged;
    if (!CheckRemoteDebuggerPresent(process, &debugged)) {
        printf("Debugger-status query failed: Win32 error %lu\n", GetLastError());
        CloseHandle(process);
        return 1;
    }
    printf("Windows debugger present=%s\n", debugged ? "yes" : "no");
    if (!known_header(process, base)) { puts("Loaded PE identity is unsupported or unreadable."); goto done; }

    /* shortcut: only this fingerprint's mapped objects are inspected, verify new builds before extending. */
    ULONG_PTR root, table, slots;
    DWORD slot;
    if (!read_pointer(process, base + 0x0a882a18, &root) ||
        !read_pointer(process, root + 8, &table) ||
        !read_pointer(process, table + 0xe8, &slots) ||
        !read_exact(process, base + 0x0aaf8328, &slot, sizeof(slot)) || slot >= 1024) {
        puts("Native service roots unavailable; load free roam before probing.");
        goto done;
    }
    printf("Matched Steam 6.461.691.0; PID=%lu; base=0x%llx\n", pid, (ULONGLONG)base);
    printf("Registry=0x%llx; table=0x%llx; slots=0x%llx; active_slot=%lu\n",
           (ULONGLONG)root, (ULONGLONG)table, (ULONGLONG)slots, slot);
    ULONG_PTR controller, shared_car, vehicle, vtable;
    if (find_car_controller(process, base, slots, slot, &controller)) {
        printf("Current-car controller=0x%llx (callback identities matched)\n", (ULONGLONG)controller);
        if (read_pointer(process, controller + 0xf0, &shared_car) &&
            read_pointer(process, shared_car + 0x28, &vehicle) &&
            read_pointer(process, vehicle, &vtable) && vtable >= base && vtable < base + 0x0b3c0000) {
            printf("Vehicle owner candidate=0x%llx; vtable RVA=0x%llx\n",
                   (ULONGLONG)vehicle, (ULONGLONG)(vtable - base));
            float position[3];
            if (read_vehicle_position(process, base, vehicle, position))
                printf("Cached native XYZ=(%.6f, %.6f, %.6f)\n", position[0], position[1], position[2]);
            else puts("Candidate native position unavailable or invalid.");
            if (read_physics_position(process, base, vehicle, position))
                printf("Physics native XYZ=(%.6f, %.6f, %.6f)\n", position[0], position[1], position[2]);
            else puts("Physics position unavailable or physics identity unmatched.");
        } else puts("Vehicle owner candidate unavailable.");
    } else puts("Current-car controller did not match the bounded callback scan.");
    puts("Native registry read succeeded. Vehicle creation and movement are still unverified.");
    status = 0;
done:
    CloseHandle(process);
    return status;
}

void entry(void)
{
    int status = probe();
    fflush(NULL);
    ExitProcess(status);
}
#endif

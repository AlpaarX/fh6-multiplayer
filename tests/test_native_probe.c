#define PROBE_SELF_TEST
#include "native/native_probe.c"

static int check(BOOL passed, const char *label)
{
    printf("%s: %s\n", passed ? "PASS" : "FAIL", label);
    return passed ? 0 : 1;
}

static int check_controller_chain(void)
{
    const ULONG_PTR base = 0x140000000;
    ULONGLONG service[0xf0 / 8] = {0}, subscription[0xb0 / 8] = {0};
    ULONGLONG wrapper[0x68 / 8] = {0}, owner[0x50 / 8] = {0};
    ULONGLONG car[1] = {0}, identity = 0x12345678;
    ULONGLONG mappings[2] = {0, (ULONG_PTR)wrapper};
    ULONGLONG subscriptions[1] = {(ULONG_PTR)subscription};
    ULONGLONG slots[2] = {(ULONG_PTR)service, 0};
    service[0xd8 / 8] = (ULONG_PTR)subscriptions;
    service[0xe0 / 8] = service[0xd8 / 8] + sizeof(subscriptions);
    service[0xe8 / 8] = service[0xe0 / 8];
    subscription[0] = base + 0x06cf6260;
    subscription[0x38 / 8] = (ULONG_PTR)mappings;
    DWORD count = 1, command = 0x10e;
    memcpy((BYTE *)subscription + 0x44, &count, 4);
    memcpy((BYTE *)subscription + 0xa0, &command, 4);
    subscription[0xa8 / 8] = (ULONG_PTR)&identity;
    wrapper[0] = base + 0x06c37318;
    wrapper[0x20 / 8] = base + 0x06c37358;
    wrapper[0x28 / 8] = base + 0x06faf328;
    wrapper[0x30 / 8] = base + 0x04aaad70;
    wrapper[0x40 / 8] = (ULONG_PTR)owner;
    wrapper[0x60 / 8] = (ULONG_PTR)wrapper + 0x28;
    owner[0] = base + 0x06fae4a8;
    owner[0x38 / 8] = identity;
    owner[0x40 / 8] = (ULONG_PTR)car;
    ULONG_PTR result;
    HANDLE process = GetCurrentProcess();
    int failures = check(find_car_controller(process, base, (ULONG_PTR)slots, 0, &result) &&
                         result == (ULONG_PTR)car, "resolve synthetic current-car callback chain");
    wrapper[0]++;
    failures += check(!find_car_controller(process, base, (ULONG_PTR)slots, 0, &result) && !result,
                      "reject callback identity mismatch");
    wrapper[0]--;
    count = 65;
    memcpy((BYTE *)subscription + 0x44, &count, 4);
    failures += check(!find_car_controller(process, base, (ULONG_PTR)slots, 0, &result),
                      "bound callback mapping count");
    count = 1;
    memcpy((BYTE *)subscription + 0x44, &count, 4);
    service[0xe0 / 8] = service[0xd8 / 8] + 0x8008;
    service[0xe8 / 8] = service[0xe0 / 8];
    failures += check(!find_car_controller(process, base, (ULONG_PTR)slots, 0, &result),
                      "bound subscription array size");
    failures += check(!find_car_controller(process, base, (ULONG_PTR)slots, 1024, &result),
                      "reject out-of-range service slot");
    return failures;
}

static int check_position_read(void)
{
    _Alignas(8) static BYTE vehicle[0x9010];
    ULONG_PTR base = 0x140000000, vtable = base + 0x064a3d38;
    const float expected[3] = {-2139.15625f, 141.75f, -2958.5f};
    float actual[3];
    memcpy(vehicle, &vtable, sizeof(vtable));
    memcpy(vehicle + 0x9000, expected, sizeof(expected));
    HANDLE process = GetCurrentProcess();
    int failures = check(read_vehicle_position(process, base, (ULONG_PTR)vehicle, actual) &&
                         !memcmp(actual, expected, sizeof(actual)), "read typed vehicle XYZ");
    vtable++;
    memcpy(vehicle, &vtable, sizeof(vtable));
    failures += check(!read_vehicle_position(process, base, (ULONG_PTR)vehicle, actual),
                      "reject position from unknown vehicle identity");
    vtable--;
    memcpy(vehicle, &vtable, sizeof(vtable));
    const DWORD nan_bits = 0x7fc00000;
    memcpy(vehicle + 0x9000, &nan_bits, sizeof(nan_bits));
    failures += check(!read_vehicle_position(process, base, (ULONG_PTR)vehicle, actual),
                      "reject non-finite native position");
    _Alignas(8) BYTE physics_object[0x580] = {0};
    ULONG_PTR physics = (ULONG_PTR)physics_object + 0x570;
    vtable = base + 0x06c4b5f0;
    memcpy(physics_object + 0x570, &vtable, sizeof(vtable));
    memcpy(vehicle + 0x7740, &physics, sizeof(physics));
    memcpy(physics_object + 0x40, expected, sizeof(expected));
    failures += check(read_physics_position(process, base, (ULONG_PTR)vehicle, actual) &&
                      !memcmp(actual, expected, sizeof(actual)), "read separate physics XYZ");
    vtable++;
    memcpy(physics_object + 0x570, &vtable, sizeof(vtable));
    failures += check(!read_physics_position(process, base, (ULONG_PTR)vehicle, actual),
                      "reject unknown physics identity");
    vtable--;
    memcpy(physics_object + 0x570, &vtable, sizeof(vtable));
    memcpy(physics_object + 0x40, &nan_bits, sizeof(nan_bits));
    failures += check(!read_physics_position(process, base, (ULONG_PTR)vehicle, actual),
                      "reject non-finite physics XYZ");
    return failures;
}

void entry(void)
{
    HANDLE process = GetCurrentProcess();
    ULONG_PTR value = 0x12340000, actual = 0;
    int failures = check(read_pointer(process, (ULONG_PTR)&value, &actual) && actual == value,
                         "read pointer from own process");
    value = 7;
    failures += check(!read_pointer(process, (ULONG_PTR)&value, &actual), "reject invalid pointer");
    failures += check(!read_exact(process, 0, &actual, sizeof(actual)), "reject inaccessible memory");

    static BYTE image[1024];
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)image;
    IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(image + 128);
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 128;
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    nt->FileHeader.TimeDateStamp = 0x6aba8552;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfImage = 0x0b3c0000;
    failures += check(known_header(process, (ULONG_PTR)image), "recognize expected PE metadata");
    nt->FileHeader.TimeDateStamp++;
    failures += check(!known_header(process, (ULONG_PTR)image), "reject unknown PE timestamp");
    nt->FileHeader.TimeDateStamp--;
    dos->e_lfanew = -1;
    failures += check(!known_header(process, (ULONG_PTR)image), "reject invalid PE header offset");
    failures += check_controller_chain();
    failures += check_position_read();

    WCHAR directory[MAX_PATH], path[MAX_PATH];
    BYTE digest[32];
    const BYTE empty_digest[32] = {
        0xe3,0xb0,0xc4,0x42,0x98,0xfc,0x1c,0x14,0x9a,0xfb,0xf4,0xc8,0x99,0x6f,0xb9,0x24,
        0x27,0xae,0x41,0xe4,0x64,0x9b,0x93,0x4c,0xa4,0x95,0x99,0x1b,0x78,0x52,0xb8,0x55
    };
    const BYTE abc_digest[32] = {
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad
    };
    DWORD length = GetTempPathW(MAX_PATH, directory);
    if (!length || length >= MAX_PATH || !GetTempFileNameW(directory, L"fh6", 0, path)) {
        failures += check(FALSE, "create hash fixture");
    } else {
        BOOL hashed = hash_file(path, digest);
        failures += check(hashed && !memcmp(digest, empty_digest, 32),
                          "SHA-256 matches independent empty-file vector");
        failures += check(hashed && memcmp(digest, expected_digest, 32) != 0, "reject unsupported digest");
        HANDLE fixture = CreateFileW(path, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING, 0, NULL);
        DWORD written = 0;
        BOOL wrote = fixture != INVALID_HANDLE_VALUE && WriteFile(fixture, "abc", 3, &written, NULL);
        if (fixture != INVALID_HANDLE_VALUE) CloseHandle(fixture);
        failures += check(wrote && written == 3 && hash_file(path, digest) &&
                          !memcmp(digest, abc_digest, 32), "SHA-256 matches independent abc vector");
        DeleteFileW(path);
    }
    fflush(NULL);
    ExitProcess(failures ? 1 : 0);
}

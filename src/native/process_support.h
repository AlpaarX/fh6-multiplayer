#pragma once
/* Build-specific process reads and identity validation; no executable entry point. */
#include <windows.h>
#include <tlhelp32.h>
#include <wincrypt.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

/* Mapping facts: HTTPJXRDN/FH6-Forzavista, GameBuildProfile.cs, Steam 6.461.691.0. */
static const BYTE expected_digest[32] = {
    0xb8,0xc1,0x8e,0xc8,0x8a,0xb3,0x14,0x3d,0xa0,0x3c,0x3b,0xb9,0xbd,0x9d,0x07,0x61,
    0xf2,0x3e,0x00,0xf8,0x09,0xb1,0xbd,0x9d,0x50,0xcf,0x07,0x49,0x6e,0x5d,0x1c,0xe5
};

static BOOL read_exact(HANDLE process, ULONG_PTR address, void *output, SIZE_T size)
{
    SIZE_T count = 0;
    return ReadProcessMemory(process, (void *)address, output, size, &count) && count == size;
}

static BOOL read_pointer(HANDLE process, ULONG_PTR address, ULONG_PTR *output)
{
    return read_exact(process, address, output, sizeof(*output)) &&
           *output >= 0x10000 && *output < 0x0000800000000000ULL && (*output & 7) == 0;
}

static ULONGLONG field64(const BYTE *data, SIZE_T offset)
{
    ULONGLONG value;
    memcpy(&value, data + offset, sizeof(value));
    return value;
}

static DWORD field32(const BYTE *data, SIZE_T offset)
{
    DWORD value;
    memcpy(&value, data + offset, sizeof(value));
    return value;
}

static BOOL read_xyz(HANDLE process, ULONG_PTR address, float position[3])
{
    return read_exact(process, address, position, 3 * sizeof(float)) &&
           isfinite(position[0]) && isfinite(position[1]) && isfinite(position[2]);
}

static BOOL read_vehicle_position(HANDLE process, ULONG_PTR base, ULONG_PTR vehicle, float position[3])
{
    ULONG_PTR vtable;
    /* shortcut: this build's cached XYZ matched moving telemetry, revalidate layout on other builds. */
    return read_pointer(process, vehicle, &vtable) && vtable == base + 0x064a3d38 &&
           read_xyz(process, vehicle + 0x9000, position);
}

static BOOL read_physics_position(HANDLE process, ULONG_PTR base, ULONG_PTR vehicle, float position[3])
{
    ULONG_PTR vtable, physics;
    /* The live getter at RVA 0x0317d900 reads XYZ at interface - 0x530. */
    return read_pointer(process, vehicle, &vtable) && vtable == base + 0x064a3d38 &&
           read_pointer(process, vehicle + 0x7740, &physics) &&
           read_pointer(process, physics, &vtable) && vtable == base + 0x06c4b5f0 &&
           read_xyz(process, physics - 0x530, position);
}

/* Layout facts: FH6-Forzavista NativeCarControl.cs; no native functions are called. */
static BOOL find_car_controller(HANDLE process, ULONG_PTR base, ULONG_PTR slots, DWORD slot,
                                ULONG_PTR *controller)
{
    ULONG_PTR service, begin, end, capacity;
    *controller = 0;
    if (slot >= 1024 || !read_pointer(process, slots + slot * 0x10ULL, &service) ||
        !read_pointer(process, service + 0xd8, &begin) ||
        !read_exact(process, service + 0xe0, &end, sizeof(end)) ||
        !read_exact(process, service + 0xe8, &capacity, sizeof(capacity)) ||
        end < begin || capacity < end || end - begin > 0x8000 || ((end - begin) & 7)) return FALSE;
    for (ULONG_PTR entry = begin; entry < end; entry += 8) {
        ULONG_PTR subscription;
        BYTE data[0xb0];
        if (!read_pointer(process, entry, &subscription) ||
            !read_exact(process, subscription, data, sizeof(data)) ||
            field64(data, 0) != base + 0x06cf6260 || field32(data, 0xa0) != 0x10e) continue;
        DWORD count = field32(data, 0x44) & 0x3ff;
        ULONG_PTR mappings;
        if (!count || count > 64 || !read_pointer(process, subscription + 0x38, &mappings)) continue;
        for (DWORD index = 0; index < count; index++) {
            ULONG_PTR callback, owner, link, identity;
            BYTE wrapper[0x68], owner_data[0x50];
            if (!read_pointer(process, mappings + index * 0x10ULL + 8, &callback) ||
                !read_exact(process, callback, wrapper, sizeof(wrapper)) ||
                field64(wrapper, 0) != base + 0x06c37318 ||
                field64(wrapper, 0x20) != base + 0x06c37358 ||
                field64(wrapper, 0x28) != base + 0x06faf328 ||
                field64(wrapper, 0x30) != base + 0x04aaad70 ||
                field64(wrapper, 0x60) != callback + 0x28 ||
                !read_pointer(process, callback + 0x40, &owner) ||
                !read_exact(process, owner, owner_data, sizeof(owner_data)) ||
                field64(owner_data, 0) != base + 0x06fae4a8 ||
                !read_pointer(process, subscription + 0xa8, &link) ||
                !read_exact(process, link, &identity, sizeof(identity)) ||
                field64(owner_data, 0x38) != identity ||
                !read_pointer(process, owner + 0x40, controller)) continue;
            return TRUE;
        }
    }
    *controller = 0;
    return FALSE;
}

static BOOL known_header(HANDLE process, ULONG_PTR base)
{
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    if (!read_exact(process, base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew < (LONG)sizeof(dos) || dos.e_lfanew > 4096)
        return FALSE;
    return read_exact(process, base + dos.e_lfanew, &nt, sizeof(nt)) &&
           nt.Signature == IMAGE_NT_SIGNATURE && nt.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
           nt.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
           nt.FileHeader.TimeDateStamp == 0x6aba8552 && nt.OptionalHeader.SizeOfImage == 0x0b3c0000;
}

static BOOL hash_file(const WCHAR *path, BYTE digest[32])
{
    HCRYPTPROV provider = 0;
    HCRYPTHASH hash = 0;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    BOOL success = FALSE;
    static BYTE buffer[65536];
    DWORD count, digest_size = 32;
    if (!CryptAcquireContextW(&provider, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) ||
        !CryptCreateHash(provider, CALG_SHA_256, 0, 0, &hash)) goto done;
    for (;;) {
        if (!ReadFile(file, buffer, sizeof(buffer), &count, NULL)) goto done;
        if (!count) break;
        if (!CryptHashData(hash, buffer, count, 0)) goto done;
    }
    success = CryptGetHashParam(hash, HP_HASHVAL, digest, &digest_size, 0) && digest_size == 32;
done:
    if (hash) CryptDestroyHash(hash);
    if (provider) CryptReleaseContext(provider, 0);
    CloseHandle(file);
    return success;
}


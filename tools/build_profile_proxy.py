#!/usr/bin/env python3
"""Generate ABI-preserving export stubs for the optional startup save provider."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
NAMES = '''AddUserWithUiAsync AddUserWithUiResult GetFolder GetFolderSize GetRemainingQuota
GetSaveDescriptionForDebug GetSaveDescriptionSizeForDebug GetStatsJsonForDebug GetStatsJsonSizeForDebug
Initialize IsConnectedToCloud PauseUploadForDebug ResetCloudAsync ResetCloudResult ResumeUploadForDebug
SetActiveDeviceChangedCallback SetActiveDevicePollForceChangeForDebug SetActiveDevicePollIntervalForDebug
SetForceNullPendingManifestForDebug SetForceOutOfStorageErrorForDebug SetForceSyncFailedErrorForDebug
SetMockDataFolderForDebug SetMockDeviceIdForDebug SetMockForceOfflineForDebug SetMockManifestOffsetForDebug
SetMockRootFolderForDebug SetSaveDescriptionAsync SetSaveDescriptionResult SetUiActiveDeviceContentionResponse
SetUiCallbacks SetUiConflictResponse SetUiOutOfStorageResponse SetUiProgressResponse SetUiSyncFailedResponse
SetWriteManifestsToDiskForDebug UiProgressGetProgress UninitializeAsync UninitializeResult UploadWithUiAsync
UploadWithUiResult'''.split()
HANDLERS = dict(Initialize='initialize', AddUserWithUiAsync='add', GetFolder='get_folder',
                GetFolderSize='size', GetRemainingQuota='quota', IsConnectedToCloud='connected',
                UploadWithUiAsync='upload', SetSaveDescriptionAsync='description',
                UninitializeAsync='uninitialize')
for name in NAMES:
    if name.endswith('Result') and not name.startswith('ResetCloud'):
        HANDLERS[name] = 'result'
    elif name.startswith('SetUi') or name == 'SetActiveDeviceChangedCallback':
        HANDLERS[name] = 'noop'


def main():
    build = ROOT / 'build'
    header = 'static const char *profile_export_names[]={\n' + ''.join(f'"PFGameSaveFiles{n}",\n' for n in NAMES) + '};\n'
    header += 'static void *profile_handlers[]={\n' + ''.join(f'(void *)profile_{HANDLERS.get(n, "unsupported")},\n' for n in NAMES) + '};\n'
    (build / 'profile_exports.h').write_text(header)
    # Keep all argument registers and the caller's stack arguments intact. This
    # also handles the ten-argument SetUiCallbacks ABI in the supported game DLL.
    assembly = '.intel_syntax noprefix\n.text\n'
    for i, name in enumerate(NAMES):
        assembly += f'''.global PFGameSaveFiles{name}
PFGameSaveFiles{name}:
    push rcx
    push rdx
    push r8
    push r9
    sub rsp, 40
    mov ecx, {i}
    mov rdx, rdi
    mov r8, [rsp+72]
    call profile_resolve
    add rsp, 40
    pop r9
    pop r8
    pop rdx
    pop rcx
    jmp rax
'''
    (build / 'profile_exports.S').write_text(assembly)
    (build / 'profile_exports.def').write_text('LIBRARY PlayFabGameSave\nEXPORTS\n' + ''.join(f' PFGameSaveFiles{n} @{i+1}\n' for i, n in enumerate(NAMES)))
    subprocess.run(['clang', '--target=x86_64-w64-windows-gnu', '-c', str(build / 'profile_exports.S'), '-o', str(build / 'profile_exports.obj')], check=True)


if __name__ == '__main__':
    main()

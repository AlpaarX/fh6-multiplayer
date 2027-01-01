#include <windows.h>
#include <stdio.h>

__declspec(dllexport) volatile LONG fixture_position = 0;
__declspec(dllexport) volatile DWORD fixture_writer_tid = 0;
__declspec(dllexport) volatile LONG fixture_exception_request = 0;
__declspec(dllexport) volatile LONG fixture_exception_count = 0;

static LONG CALLBACK handle_exception(EXCEPTION_POINTERS *exception)
{
    if (exception->ExceptionRecord->ExceptionCode != 0xe0424648) return EXCEPTION_CONTINUE_SEARCH;
    InterlockedIncrement(&fixture_exception_count);
    return EXCEPTION_CONTINUE_EXECUTION;
}

static DWORD WINAPI writer(void *unused)
{
    (void)unused;
    fixture_writer_tid = GetCurrentThreadId();
    printf("fixture_writer_tid=%lu\n", fixture_writer_tid);
    fflush(NULL);
    for (int i = 0; i < 20; i++) {
        Sleep(500);
        if (InterlockedExchange(&fixture_exception_request, 0)) RaiseException(0xe0424648, 0, 0, NULL);
        InterlockedIncrement(&fixture_position);
    }
    return 0;
}

void entry(void)
{
    PVOID handler = AddVectoredExceptionHandler(1, handle_exception);
    if (!handler) ExitProcess(1);
    RaiseException(0xe0424648, 0, 0, NULL);
    if (fixture_exception_count != 1) ExitProcess(1);
    printf("fixture_pid=%lu position=%p writer_tid_address=%p exception_request=%p exception_count=%p\n",
           GetCurrentProcessId(), (const void *)&fixture_position, (const void *)&fixture_writer_tid,
           (const void *)&fixture_exception_request, (const void *)&fixture_exception_count);
    fflush(NULL);
    HANDLE thread = CreateThread(NULL, 0, writer, NULL, 0, NULL);
    if (!thread) ExitProcess(1);
    DWORD wait = WaitForSingleObject(thread, 30000);
    BOOL success = wait == WAIT_OBJECT_0 && fixture_position == 20 && fixture_writer_tid != 0;
    printf("fixture_complete=%s position=%ld handled_exceptions=%ld\n",
           success ? "PASS" : "FAIL", fixture_position, fixture_exception_count);
    CloseHandle(thread);
    RemoveVectoredExceptionHandler(handler);
    fflush(NULL);
    ExitProcess(success ? 0 : 1);
}

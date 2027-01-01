"""Compile the real Wine cleanup function with stubs; never launch Wine or the game."""

import resource
import subprocess
import sys
import tempfile
from pathlib import Path


HARNESS = r'''
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>

enum be_xpoint_type { be_xpoint_break, be_xpoint_watch_exec,
                      be_xpoint_watch_read, be_xpoint_watch_write };
typedef struct { unsigned dr7; } dbg_ctx_t;
struct list { struct list *next, *prev; };
struct gdb_xpoint { struct list entry; enum be_xpoint_type type;
                    void *addr; unsigned value, size; };
struct backend_cpu { int (*remove_Xpoint)(void *, void *, dbg_ctx_t *,
                         enum be_xpoint_type, void *, unsigned, unsigned); };
struct dbg_process { struct backend_cpu *be_cpu; void *handle, *process_io; unsigned long pid; };
struct dbg_thread { unsigned long tid; };
struct gdb_context { struct dbg_process *process; };
static int calls, errors, fail_backend;
static unsigned char instruction;
static void log_error(const char *format, ...) { (void)format; ++errors; }
#define ERR log_error
static void list_remove(struct list *entry)
{
    entry->prev->next = entry->next;
    entry->next->prev = entry->prev;
}
static int remove_xpoint(void *handle, void *io, dbg_ctx_t *ctx,
                         enum be_xpoint_type type, void *addr, unsigned value, unsigned size)
{
    (void)handle; (void)io; (void)size;
    ++calls;
    if (fail_backend) return 0;
    if (type == be_xpoint_break) *(unsigned char *)addr = value;
    else {
        assert(ctx && "hardware removal received a null context");
        ctx->dr7 &= ~(1u << value);
    }
    return 1;
}
/* CLEANUP_FUNCTION */
int main(void)
{
    struct backend_cpu cpu = {remove_xpoint};
    struct dbg_process process = {&cpu, NULL, NULL, 1};
    struct gdb_context gdbctx = {&process};
    struct dbg_thread thread = {2};
    unsigned checks = 0;
    for (int type = be_xpoint_break; type <= be_xpoint_watch_write; ++type)
    for (int live = 0; live <= 1; ++live)
    for (int failure = 0; failure <= 1; ++failure) {
        struct list head = {&head, &head};
        struct gdb_xpoint *x = malloc(sizeof(*x));
        assert(x);
        *x = (struct gdb_xpoint){{&head, &head}, type, &instruction, 0, 1};
        head.next = head.prev = &x->entry;
        dbg_ctx_t ctx = {1};
        calls = errors = 0;
        fail_backend = failure;
        instruction = 0xcc;
        gdbctx_delete_xpoint(&gdbctx, live ? &thread : NULL, live ? &ctx : NULL, x);
        int expected = live || type == be_xpoint_break;
        assert(calls == expected && errors == (expected && failure));
        assert(head.next == &head && head.prev == &head);
        assert(instruction == ((type == be_xpoint_break && !failure) ? 0 : 0xcc));
        assert(ctx.dr7 == ((live && type != be_xpoint_break && !failure) ? 0u : 1u));
        ++checks;
    }
    printf("PASS: %u cleanup cases\n", checks);
}
'''


def main():
    source = Path(sys.argv[1]).read_text()
    patch = Path(__file__).resolve().parents[1] / "patches/winedbg-null-context.patch"
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    with tempfile.TemporaryDirectory(prefix="fh6-cleanup-") as directory:
        root = Path(directory)
        target = root / "programs/winedbg/gdbproxy.c"
        target.parent.mkdir(parents=True)
        target.write_text(source)
        subprocess.run(["git", "apply", "--check", str(patch)], cwd=root, check=True)
        subprocess.run(["git", "apply", str(patch)], cwd=root, check=True)
        for label, contents in (("original", source), ("patched", target.read_text())):
            function = contents.split("static void gdbctx_delete_xpoint(", 1)[1]
            function = "static void gdbctx_delete_xpoint(" + function.split("\n}", 1)[0] + "\n}"
            test = root / (label + ".c")
            test.write_text(HARNESS.replace("/* CLEANUP_FUNCTION */", function))
            binary = root / label
            subprocess.run(["clang", "-std=c11", "-Wall", "-Wextra", "-Werror",
                            "-fsanitize=address,undefined", str(test), "-o", str(binary)], check=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
            if label == "original":
                assert result.returncode != 0 and "hardware removal received a null context" in result.stderr
                print("PASS: original function reproduces null-context failure")
            else:
                assert result.returncode == 0, result.stderr
                print(result.stdout, end="")


if __name__ == "__main__":
    main()

#define _GNU_SOURCE
#include <asm/perf_regs.h>
#include <errno.h>
#include <inttypes.h>
#include <linux/perf_event.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

/* CPU sampling only: no ptrace, signals, breakpoints, or target-memory writes.
 * Output contains user register/stack snapshots; keep the recordings local. */
enum { STACK_BYTES = 8192, DATA_PAGES = 64 };
#ifndef FH6_SAMPLE_PERIOD_NS
#define FH6_SAMPLE_PERIOD_NS 10000000
#endif
/* Linux x86 user-register sampling excludes DS/ES/FS/GS selectors. */
static const uint64_t register_mask = UINT64_C(0xff0fff);
struct event {
    int fd, tid;
    size_t map_size, ring_size;
    struct perf_event_mmap_page *map;
    uint64_t tail, samples, lost, hot;
};
static atomic_int fixture_tid, fixture_start, fixture_stop;
static atomic_uintptr_t fixture_low, fixture_high;

__attribute__((noinline, optimize("O0"))) static void fixture_hot(void)
{
    volatile uint64_t value = 1;
    atomic_store(&fixture_low, (uintptr_t)&&begin);
    atomic_store(&fixture_high, (uintptr_t)&&end);
begin:
    while (!atomic_load(&fixture_stop))
        value = value * UINT64_C(6364136223846793005) + 1;
end:
    (void)value;
}
static void *fixture_worker(void *unused)
{
    (void)unused;
    atomic_store(&fixture_tid, (int)syscall(SYS_gettid));
    while (!atomic_load(&fixture_start)) usleep(1000);
    fixture_hot();
    return NULL;
}
static uint64_t get64(const unsigned char **p, const unsigned char *end)
{
    uint64_t value;
    if ((size_t)(end - *p) < sizeof(value)) {
        fprintf(stderr, "Truncated perf record\n"); exit(1);
    }
    memcpy(&value, *p, sizeof(value)); *p += sizeof(value);
    return value;
}
static void copy_ring(struct event *e, void *dest, uint64_t offset, size_t size)
{
    size_t pos = offset % e->ring_size;
    size_t first = size < e->ring_size - pos ? size : e->ring_size - pos;
    unsigned char *data = (unsigned char *)e->map + e->map->data_offset;
    memcpy(dest, data + pos, first);
    memcpy((unsigned char *)dest + first, data, size - first);
}
static int drain(struct event *e, int pid, int self_test)
{
    uint64_t head = __atomic_load_n(&e->map->data_head, __ATOMIC_ACQUIRE);
    if (head - e->tail > e->ring_size) {
        fprintf(stderr, "TID %d: perf ring overrun\n", e->tid); return -1;
    }
    while (e->tail < head) {
        struct perf_event_header header;
        copy_ring(e, &header, e->tail, sizeof(header));
        if (header.size < sizeof(header) || header.size > head - e->tail) return -1;
        unsigned char *record = malloc(header.size);
        if (!record) return -1;
        copy_ring(e, record, e->tail, header.size);
        const unsigned char *p = record + sizeof(header), *end = record + header.size;
        if (header.type == PERF_RECORD_SAMPLE) {
            uint64_t ip = get64(&p, end), ids = get64(&p, end);
            uint32_t sample_pid = (uint32_t)ids, tid = (uint32_t)(ids >> 32);
            uint64_t time = get64(&p, end), abi = get64(&p, end);
            uint64_t regs[PERF_REG_X86_64_MAX] = {0};
            if (abi == PERF_SAMPLE_REGS_ABI_NONE) { free(record); return -1; }
            for (size_t i = 0; i < PERF_REG_X86_64_MAX; i++)
                if (register_mask & (UINT64_C(1) << i)) regs[i] = get64(&p, end);
            uint64_t size = get64(&p, end);
            if (size > STACK_BYTES || size > (uint64_t)(end - p)) { free(record); return -1; }
            const unsigned char *stack = p; p += size;
            uint64_t used = size ? get64(&p, end) : 0;
            if (used > size || sample_pid != (uint32_t)pid || tid != (uint32_t)e->tid) {
                free(record); return -1;
            }
            e->samples++;
            if (self_test && ip >= atomic_load(&fixture_low) && ip < atomic_load(&fixture_high)
                && used && regs[PERF_REG_X86_SP] && regs[PERF_REG_X86_IP]) e->hot++;
            if (!self_test) {
                printf("{\"pid\":%u,\"tid\":%u,\"time_ns\":%" PRIu64
                       ",\"ip\":\"0x%" PRIx64 "\",\"abi\":%" PRIu64 ",\"regs\":[",
                       sample_pid, tid, time, ip, abi);
                for (size_t i = 0; i < PERF_REG_X86_64_MAX; i++)
                    printf("%s\"0x%" PRIx64 "\"", i ? "," : "", regs[i]);
                printf("],\"stack\":\"");
                for (uint64_t i = 0; i < used; i++) printf("%02x", stack[i]);
                puts("\"}");
            }
        } else if (header.type == PERF_RECORD_LOST) {
            (void)get64(&p, end); e->lost += get64(&p, end);
        }
        free(record); e->tail += header.size;
    }
    __atomic_store_n(&e->map->data_tail, e->tail, __ATOMIC_RELEASE);
    return 0;
}
static int open_event(struct event *e, int tid)
{
    struct perf_event_attr attr = {0};
    attr.type = PERF_TYPE_SOFTWARE; attr.size = sizeof(attr);
    attr.config = PERF_COUNT_SW_CPU_CLOCK; attr.sample_period = FH6_SAMPLE_PERIOD_NS;
    attr.sample_type = PERF_SAMPLE_IP | PERF_SAMPLE_TID | PERF_SAMPLE_TIME
                    | PERF_SAMPLE_REGS_USER | PERF_SAMPLE_STACK_USER;
    attr.sample_regs_user = register_mask;
    attr.sample_stack_user = STACK_BYTES;
    attr.disabled = 1; attr.exclude_kernel = 1; attr.exclude_hv = 1;
    attr.wakeup_events = 1;
    e->tid = tid;
    e->fd = (int)syscall(SYS_perf_event_open, &attr, tid, -1, -1, PERF_FLAG_FD_CLOEXEC);
    if (e->fd < 0) { perror("perf_event_open"); return -1; }
    e->map_size = (size_t)sysconf(_SC_PAGESIZE) * (DATA_PAGES + 1);
    e->map = mmap(NULL, e->map_size, PROT_READ | PROT_WRITE, MAP_SHARED, e->fd, 0);
    if (e->map == MAP_FAILED) { perror("perf mmap"); close(e->fd); return -1; }
    e->ring_size = e->map->data_size;
    return 0;
}
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
int main(int argc, char **argv)
{
    int self_test = argc == 2 && !strcmp(argv[1], "--self-test");
    int pid; double seconds; pthread_t worker;
    struct event events[32] = {0}; size_t count;
    if (self_test) {
        pid = getpid(); seconds = 0.75; count = 1;
        if (pthread_create(&worker, NULL, fixture_worker, NULL)) return 1;
        while (!atomic_load(&fixture_tid)) usleep(1000);
        events[0].tid = atomic_load(&fixture_tid);
    } else {
        if (argc < 4 || argc > 35) {
            fprintf(stderr, "Usage: %s --self-test | PID SECONDS TID [TID ...]\n", argv[0]); return 2;
        }
        pid = atoi(argv[1]); seconds = atof(argv[2]); count = (size_t)argc - 3;
        if (pid <= 0 || seconds <= 0 || seconds > 30) return 2;
        for (size_t i = 0; i < count; i++) {
            events[i].tid = atoi(argv[i + 3]);
            char path[96]; snprintf(path, sizeof(path), "/proc/%d/task/%d/status", pid, events[i].tid);
            if (events[i].tid <= 0 || access(path, R_OK)) { perror("target TID membership"); return 1; }
        }
    }
    size_t opened = 0; int result = 0;
    fprintf(stderr, "user_cpu_period_ns=%d stack_bytes=%d register_mask=0x%" PRIx64 "\n",
            FH6_SAMPLE_PERIOD_NS, STACK_BYTES, register_mask);
    for (; opened < count; opened++)
        if (open_event(&events[opened], events[opened].tid)) { result = 1; break; }
    if (!result) {
        for (size_t i = 0; i < opened; i++)
            if (ioctl(events[i].fd, PERF_EVENT_IOC_ENABLE, 0)) result = 1;
        atomic_store(&fixture_start, 1);
        double deadline = now() + seconds;
        while (!result && now() < deadline) {
            usleep(10000);
            for (size_t i = 0; i < opened; i++)
                if (drain(&events[i], pid, self_test)) result = 1;
        }
    }
    for (size_t i = 0; i < opened; i++) {
        if (ioctl(events[i].fd, PERF_EVENT_IOC_DISABLE, 0)) result = 1;
        if (drain(&events[i], pid, self_test)) result = 1;
        fprintf(stderr, "TID=%d samples=%" PRIu64 " lost=%" PRIu64 " fixture_hot=%" PRIu64 "\n",
                events[i].tid, events[i].samples, events[i].lost, events[i].hot);
        if (events[i].lost) result = 1;
        munmap(events[i].map, events[i].map_size); close(events[i].fd);
    }
    if (self_test) {
        atomic_store(&fixture_start, 1); atomic_store(&fixture_stop, 1);
        pthread_join(worker, NULL);
        if (events[0].hot < 3) result = 1;
        fprintf(stderr, "USER_CPU_SAMPLER_SELF_TEST=%s\n", result ? "FAIL" : "PASS");
    }
    return result;
}

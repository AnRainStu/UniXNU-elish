/* Early XNU USB-only probe. No UFS command is issued. */
#include <kern/cpu_number.h>
#include <kern/debug.h>
#include <kern/processor.h>
#include <kern/sched_prim.h>
#include <kern/startup.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
#include <sys/proc.h>
#include <sys/proc_internal.h>
#include <sys/sysctl.h>
#include <sys/vm.h>
#include <mach/arm/thread_status.h>
#include <QcomXnuUsbDebug.h>
#if ELISH_OWNER_ROOT_TRACE
#include <sys/proc.h>
extern volatile int native_owner_root_apple_autherr, native_owner_root_accepted, native_owner_root_readonly;
extern volatile int native_owner_cache_stage, native_owner_cache_status, native_owner_cache_authorized;
extern volatile int native_owner_cache_root_recheck;
#endif
#if ELISH_OWNER_DATA_TRACE
extern volatile int native_owner_data_stage, native_owner_data_status;
#endif
#if ELISH_LEGACY_DISPLAY_TRACE
extern volatile uint32_t native_legacy_stage, native_legacy_probe_match, native_legacy_dt_attached,
    native_legacy_registration_calls, native_legacy_gop_width, native_legacy_gop_height;
extern volatile int native_legacy_start_result;
extern volatile uint32_t native_legacy_client_calls, native_legacy_swap_accepted_count,
    native_legacy_swap_rejected_count, native_legacy_transfer_calls, native_legacy_retirement_calls;
extern volatile int native_legacy_transfer_status;
extern volatile uint64_t native_legacy_transfer_bytes;
#endif
#if ELISH_GPU_TRACE
extern char native_gpu_rows[31][120];
extern volatile uint32_t native_gpu_changes, native_gpu_step;
extern volatile int native_gpu_addon_stage, native_gpu_addon_status, native_gpu_addon2_stage, native_gpu_addon2_status;
extern volatile int native_gpu_addon3_stage, native_gpu_addon3_status;
extern volatile int native_gpu_addon_files, native_gpu_addon_written, native_gpu_addon_same, native_gpu_addon_failed;
extern volatile int native_gpu_addon_error;
#endif

extern int snprintf(char *, size_t, const char *, ...) __printflike(3, 4);
extern size_t strlen(const char *);
extern int strcmp(const char *, const char *);
extern processor_t thread_bind(processor_t);
extern void thread_terminate_self(void);

/* A privileged, write-only sink for the owner log job; off in other boots. */
static int elish_owner_log SYSCTL_HANDLER_ARGS
{
    static const char prefix[] = "ELISH ULOG: ";
    char text[sizeof(prefix) + 768];
    unsigned enabled = 0;
    if (!PE_parse_boot_argn("elish-owner-log", &enabled, sizeof(enabled)) || enabled != 1)
        return ENOENT;
    if (!req->newptr || !req->newlen || req->newlen >= 768)
        return EINVAL;
    memcpy(text, prefix, sizeof(prefix) - 1);
    char *line = text + sizeof(prefix) - 1;
    int error = SYSCTL_IN(req, line, req->newlen);
    if (error) return error;
    for (size_t i = 0; i < req->newlen; ++i) {
        if ((unsigned char)line[i] < ' ' || line[i] == 127) line[i] = ' ';
    }
    line[req->newlen] = '\n';
    size_t size = sizeof(prefix) + req->newlen;
    return qcom_usb_debug_write(text, size) == size ? 0 : EIO;
}
SYSCTL_PROC(_debug, OID_AUTO, elish_owner_log, CTLTYPE_OPAQUE | CTLFLAG_WR | CTLFLAG_LOCKED,
    0, 0, elish_owner_log, "-", "Owner unified-log USB sink");

/* The alternate kernel linker requires definitions for these weak board hooks. */
volatile int32_t t970_muic[8];
int t970_rpmh_write(const char *name, uint32_t word, uint32_t value);
int boot_reset_bootloader(char *text, unsigned size);
void boot_progress_persist(const char *text, uint32_t color);
volatile uint32_t elish_usb_marker_ready;
volatile uint32_t elish_usb_marker_failed;
char elish_panic_text[2048];
void elish_panic_report(const char *text, size_t length);
static volatile uint32_t *restart_reason;
static unsigned panic_reset_seconds;

static void request_fastboot_reset(void)
{
    if (!restart_reason) return;
    *restart_reason = 0x77665500;
    __asm__ volatile("dsb sy" ::: "memory");
    if (*restart_reason != 0x77665500) return;
    __asm__ volatile("movz w0, #9\nmovk w0, #0x8400, lsl #16\n"
                     "mov x1, xzr\nmov x2, xzr\nmov x3, xzr\ndsb sy\nsmc #0"
                     ::: "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7",
                         "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15",
                         "x16", "x17", "memory");
}

void elish_panic_report(const char *text, size_t length)
{
    static const char prefix[] = "\nXNU PANIC: ";
    (void)qcom_usb_debug_enqueue(prefix, sizeof(prefix) - 1);
    (void)qcom_usb_debug_enqueue(text, length);
    qcom_usb_debug_panic_drain();
    if (panic_reset_seconds && panic_reset_seconds <= 3600)
        request_fastboot_reset();
}

int t970_rpmh_write(const char *name, uint32_t word, uint32_t value)
{
    return -1;
}

static void report(const char *text)
{
    volatile uint32_t *ring = (volatile uint32_t *)ml_io_map(0xb0000000, 0x200000);
    const uint32_t capacity = 0x200000 - 12;
    if (!ring || ring[0] != 0x43474244 || ring[1] >= capacity || ring[2] > capacity) {
        return;
    }
    volatile char *bytes = (volatile char *)(ring + 3);
    uint32_t next = ring[1], size = ring[2];
    for (; *text; ++text) {
        bytes[next] = *text;
        next = next + 1 == capacity ? 0 : next + 1;
        if (size < capacity) ++size;
    }
    __asm__ volatile("dsb sy" ::: "memory");
    ring[1] = next;
    ring[2] = size;
    __asm__ volatile("dsb sy" ::: "memory");
}

void boot_progress_persist(const char *text, uint32_t color)
{
    report(text);
    report("\n");
}

static void elish_screenshot_worker(void *arg, wait_result_t result)
{
    (void)arg;
    (void)result;
    processor_t cpu = cpu_to_processor(master_cpu);
    if (cpu) {
        thread_bind(cpu);
        thread_block(THREAD_CONTINUE_NULL);
        if (qcom_usb_debug_control_start()) {
            static const char ready[] = "ELISH SCREENSHOT: USB control ready\n";
            (void)qcom_usb_debug_write(ready, sizeof(ready) - 1);
            while (!panic_active()) {
                qcom_usb_debug_poll();
                if (assert_wait_timeout((event_t)&elish_usb_marker_ready, THREAD_UNINT,
                        1, NSEC_PER_MSEC) == THREAD_WAITING)
                    thread_block(THREAD_CONTINUE_NULL);
            }
        }
        thread_bind(PROCESSOR_NULL);
    }
    thread_terminate_self();
}

/* CDC trace of the offline owner root/exec checkpoints (XNU_ELISH_OWNER_TRACE). */
void elish_owner_stage(const char *stage)
{
    static const char prefix[] = "ELISH OWNER: ";
    if (!stage) return;
    (void)qcom_usb_debug_write(prefix, sizeof(prefix) - 1);
    (void)qcom_usb_debug_write(stage, strlen(stage));
    (void)qcom_usb_debug_write("\n", 1);
    (void)qcom_usb_debug_wait_drained(200);
    if (strcmp(stage, "load_init_program enter") == 0) {
        unsigned enabled = 0;
        thread_t worker = THREAD_NULL;
        if (PE_parse_boot_argn("offline-screenshot", &enabled, sizeof(enabled)) && enabled == 1 &&
            kernel_thread_start(elish_screenshot_worker, NULL, &worker) == KERN_SUCCESS)
            thread_deallocate(worker);
    }
}

void elish_owner_root_result(int apple, int owner, int readonly, unsigned device)
{
    char text[112];
    int length = snprintf(text, sizeof(text), "ELISH OWNER: root apple=%d owner=%d readonly=%d device=%u\n",
        apple, owner, readonly, device);
    if (length > 0 && (size_t)length < sizeof(text)) {
        (void)qcom_usb_debug_write(text, (size_t)length);
        (void)qcom_usb_debug_wait_drained(200);
    }
}

static volatile unsigned elish_owner_exec_count;

static bool elish_owner_watch_ui(const char *name)
{
    return strcmp(name, "Setup") == 0 || strcmp(name, "PreBoard") == 0 ||
        strcmp(name, "budd") == 0 || strcmp(name, "SpringBoard") == 0 ||
        strcmp(name, "backboardd") == 0 || strcmp(name, "lsd") == 0 ||
        strcmp(name, "com.apple.datami") == 0 || strcmp(name, "datamigrator") == 0;
}

/* Bounded so a busy launchd cannot flood the CDC channel. */
void elish_owner_exec(int pid, const char *name, const char *stage)
{
    char text[128];
    int length;
    if (!stage || !name || strcmp(stage, "exec process signature accepted") != 0) return;
    if (__atomic_fetch_add(&elish_owner_exec_count, 1u, __ATOMIC_RELAXED) >= 300 &&
        !elish_owner_watch_ui(name)) return;
    length = snprintf(text, sizeof(text), "ELISH OWNER: exec pid=%d name=%s\n", pid, name);
    if (length > 0 && (size_t)length < sizeof(text)) {
        (void)qcom_usb_debug_write(text, (size_t)length);
        (void)qcom_usb_debug_wait_drained(200);
    }
}

static volatile unsigned elish_owner_exit_count;

void elish_owner_exit(int pid, const char *name, int rv, unsigned ns, uint64_t code)
{
    char text[144];
    int length, exited = (rv & 0x7f) == 0, status = exited ? ((rv >> 8) & 0xff) : (rv & 0x7f);
    if (!name) return;
    if (__atomic_fetch_add(&elish_owner_exit_count, 1u, __ATOMIC_RELAXED) >= 200 &&
        !elish_owner_watch_ui(name)) return;
    length = snprintf(text, sizeof(text), "ELISH OWNER: exit pid=%d name=%s %s=%d ns=%u code=0x%llx\n",
        pid, name, exited ? "code" : "sig", status, ns, (unsigned long long)code);
    if (length > 0 && (size_t)length < sizeof(text)) {
        (void)qcom_usb_debug_write(text, (size_t)length);
        (void)qcom_usb_debug_wait_drained(200);
    }
}

static volatile unsigned elish_owner_breakpoint_count, elish_owner_abort_count;

extern unsigned int elish_owner_shared_region_slide(void);

static void elish_owner_user_report(const char *kind, void *state, unsigned esr, unsigned long long fault)
{
    char text[352], name[64];
    proc_t p = current_proc();
    const arm_saved_state_t *saved = state;
    const arm_saved_state64_t *s = saved && !is_saved_state32(saved) ? const_saved_state64(saved) : NULL;
    unsigned long long pc = saved ? (unsigned long long)get_saved_state_pc(saved) : 0;
    unsigned long long lr = saved ? (unsigned long long)get_saved_state_lr(saved) : 0;
    unsigned int slide = elish_owner_shared_region_slide();
    unsigned long long unslid = pc >= slide ? pc - slide : 0;
    unsigned long long lr_unslid = lr >= slide ? lr - slide : 0;
    int length;
    proc_name(p ? proc_getpid(p) : 0, name, sizeof(name));
    length = snprintf(text, sizeof(text), "ELISH OWNER: user %s pid=%d name=%s pc=0x%llx slide=0x%x upc=0x%llx ulr=0x%llx x0=0x%llx x1=0x%llx x2=0x%llx esr=0x%x far=0x%llx\n",
        kind, p ? proc_getpid(p) : 0, name, pc, slide, unslid, lr_unslid,
        s ? (unsigned long long)s->x[0] : 0, s ? (unsigned long long)s->x[1] : 0, s ? (unsigned long long)s->x[2] : 0,
        esr, fault);
    if (length > 0 && (size_t)length < sizeof(text)) {
        (void)qcom_usb_debug_write(text, (size_t)length);
        (void)qcom_usb_debug_wait_drained(200);
    }
}

/* Called from sleh.c for a user breakpoint; a bounded sample, not a hot path. */
void elish_owner_user_breakpoint(void *state, unsigned esr)
{
    if (__atomic_fetch_add(&elish_owner_breakpoint_count, 1u, __ATOMIC_RELAXED) >= 80) return;
    elish_owner_user_report("brk", state, esr, 0);
}

void elish_owner_user_abort(void *state, unsigned esr, uint64_t fault)
{
    if (__atomic_fetch_add(&elish_owner_abort_count, 1u, __ATOMIC_RELAXED) >= 80) return;
    elish_owner_user_report("abort", state, esr, fault);
}

/* The persistent-store hooks are optional for the volatile RAM Data disk. */
int native_ufs_store_write_cached(uint64_t block, uint32_t count, const void *source)
{
    extern int native_ufs_store_write(uint64_t, uint32_t, const void *);
    return native_ufs_store_write(block, count, source);
}

int ml_static_mfree_prepare(vm_offset_t vaddr, vm_size_t size)
{
    (void)vaddr;
    (void)size;
    return 0;
}

int boot_reset_bootloader(char *text, unsigned size)
{
#if ELISH_OWNER_ROOT_TRACE
    char snapshot[1800];
    char name[64] = {0};
    char data[80] = "";
    char display[224] = "";
    char gpu[900] = "";
    if (native_owner_cache_status == 0) proc_name(1, name, sizeof(name));
#if ELISH_OWNER_DATA_TRACE
    snprintf(data, sizeof(data), " Data stage=%d status=%d",
        native_owner_data_stage, native_owner_data_status);
#endif
#if ELISH_LEGACY_DISPLAY_TRACE
    snprintf(display, sizeof(display), " display stage=%u start=%d probe=%u dt=%u reg=%u gop=%ux%u clients=%u swaps=%u/%u transfer=%u/%x bytes=%llu retire=%u",
        native_legacy_stage, native_legacy_start_result, native_legacy_probe_match,
        native_legacy_dt_attached, native_legacy_registration_calls,
        native_legacy_gop_width, native_legacy_gop_height, native_legacy_client_calls,
        native_legacy_swap_accepted_count, native_legacy_swap_rejected_count,
        native_legacy_transfer_calls, (unsigned)native_legacy_transfer_status,
        (unsigned long long)native_legacy_transfer_bytes, native_legacy_retirement_calls);
#endif
#if ELISH_GPU_TRACE
    snprintf(gpu, sizeof(gpu), " gpu chg=%u step=%u addon=%d/%d,%d/%d,%d/%d files=%d w=%d eq=%d x=%d e=%d | %s | %s | %s | %s | %s",
        native_gpu_changes, native_gpu_step,
        native_gpu_addon_stage, native_gpu_addon_status, native_gpu_addon2_stage, native_gpu_addon2_status,
        native_gpu_addon3_stage, native_gpu_addon3_status, native_gpu_addon_files, native_gpu_addon_written,
        native_gpu_addon_same, native_gpu_addon_failed, native_gpu_addon_error,
        native_gpu_rows[0], native_gpu_rows[17], native_gpu_rows[19], native_gpu_rows[24], native_gpu_rows[25]);
#endif
    int length = snprintf(snapshot, sizeof(snapshot),
        "ELISH OWNER: apple=%d accepted=%d readonly=%d SystemOS stage=%d status=%d authorized=%d root_recheck=%d%s%s%s exec=%u pid1=%s\n",
        native_owner_root_apple_autherr, native_owner_root_accepted, native_owner_root_readonly,
        native_owner_cache_stage, native_owner_cache_status, native_owner_cache_authorized,
        native_owner_cache_root_recheck, data, display, gpu, elish_owner_exec_count, name);
    if (length > 0 && (size_t)length < sizeof(snapshot)) {
        qcom_usb_debug_write(snapshot, (size_t)length);
        qcom_usb_debug_wait_drained(1000);
    }
#endif
    report("ELISH USB: requesting bootloader reset\n");
    request_fastboot_reset();
    snprintf(text, size, "bootloader reset did not complete");
    report("ELISH USB: bootloader reset did not complete\n");
    return -1;
}

static void usbSmoke(void)
{
    static const char marker[] = "ELISH XNU USB READY\n";
    struct qcom_usb_debug_status status = {0};
    char text[240];

    /* Map the stock DT restart_reason once, before a panic can hold VM locks. */
    volatile uint32_t *imem = (volatile uint32_t *)ml_io_map(0x146bf000, 0x1000);
    if (imem) restart_reason = imem + 0x65c / sizeof(*imem);
    PE_parse_boot_argn("native-ufs-root-reset", &panic_reset_seconds, sizeof(panic_reset_seconds));
    report("\nELISH USB: starting XNU CDC\n");
    int initialized = qcom_usb_debug_init();
    int drained = initialized && qcom_usb_debug_write(marker, sizeof(marker) - 1) == sizeof(marker) - 1 &&
        qcom_usb_debug_wait_drained(7000);
    if (initialized && drained) {
        __atomic_store_n(&elish_usb_marker_ready, 1u, __ATOMIC_RELEASE);
    } else {
        __atomic_store_n(&elish_usb_marker_failed, 1u, __ATOMIC_RELEASE);
    }
    qcom_usb_debug_peek_status(&status);
    snprintf(text, sizeof(text), "ELISH USB: init=%d drained=%d phase=%u error=%u qualify=%u domain=%u/%u core=%d polls=%u trace=%u/%x/%x\n",
        initialized, drained, status.phase, status.error, status.qcom_result, status.domain_result,
        status.domain_stage, status.core_result, status.poll_calls, status.last_trace, status.trace_a, status.trace_b);
    report(text);
}
STARTUP(KPRINTF, STARTUP_RANK_SECOND, usbSmoke);

// SPDX-License-Identifier: BSD-2-Clause-Patent
// No-op definitions of the probe hooks the patched XNU references while pipa_defconfig leaves their component out.
// Each hook runs only on its boot argument, which board.toml does not pass; the kernel link needs the symbol anyway.

// Hooks the display board half calls, absent from this port: HID, GPU, key store and PCIe.
int native_hid_input_probe(void) { return 0; }
void native_keystore_probe(void) {}
void alioth_pcie_init(void) {}
// Declared weak by the display probe; this port has no implementation of them yet.
void alioth_backlight_probe(void) {}
void alioth_buttons_probe(void) {}
void sheng_cpufreq_probe(void) {}

// ArmCpu probes this optional XNU hook before enabling platform sleep.
// Optional UFS direct-scanout helpers; the default path copies through the firmware framebuffer.
unsigned int native_ufs_dpu_map(unsigned int slot, const unsigned long long *pages, unsigned int count)
{
    (void)slot; (void)pages; (void)count;
    return 0;
}
volatile unsigned int native_ufs_dpu_state = 0;

// GopFramebuffer reports its surfaces in pixels here; the display bounds compare bytes.
extern unsigned long long native_legacy_surface_stride_raw(void *);
extern unsigned long long native_legacy_surface_allocation(void *);
extern unsigned long long native_legacy_surface_height(void *);
unsigned long long native_legacy_surface_stride(void *surface)
{
    unsigned long long stride = native_legacy_surface_stride_raw(surface);
    unsigned long long allocation = native_legacy_surface_allocation(surface);
    unsigned long long height = native_legacy_surface_height(surface);
    if (stride && allocation && height && stride <= allocation / height / 4) return stride * 4;
    return stride;
}


// The GPU trace and fence counters belong to the A740 service, which the A650 archive leaves out.
int native_gpu_trace_enabled(void) { return 0; }
void native_gpu_trace_record(unsigned int event, unsigned int pid, const unsigned long long *values, unsigned int count)
{
    (void)event; (void)pid; (void)values; (void)count;
}
_Bool native_adreno_fences(unsigned int *submitted, unsigned int *retired)
{
    (void)submitted; (void)retired;
    return 0;
}
_Bool native_adreno_fences_detail(unsigned int *submitted, unsigned int *retired, unsigned int *detail)
{
    (void)submitted; (void)retired; (void)detail;
    return 0;
}

// The sheng UFS log export lives in the board's UFS kit, which this port does not carry.
int boot_log_export_put(unsigned int generation, unsigned int total, unsigned int offset,
    const void *data, unsigned int size)
{
    (void)generation; (void)total; (void)offset; (void)data; (void)size;
    return 0;
}

typedef unsigned int boolean_t;
void (*arm64_platform_sleep_hook)(boolean_t boot_cpu) = 0;

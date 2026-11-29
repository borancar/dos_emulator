/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The Unicorn backend: a 386 in flat mode under Unicorn, over this process's
 * own memory, so the same IO layer and the same addresses serve here and in
 * the native build. The debuggable one: breakpoints, a write watch, a memory
 * dump at an address, and a trace of the last basic blocks.
 *
 * Every mapping is uc_mem_map_ptr over the pages le.c mapped. The descriptor
 * table lives in the ROM area; the CPU runs at ring 0 with DPL 0 descriptors.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unicorn/unicorn.h>

#include "guest.h"
#include "io.h"
#include "le.h"
#include "vga.h"
#include "backend.h"
#include "sb.h"
#include "hw.h"
#include "rm.h"
#include "game.h"

static uc_engine *uc;
static int gdt_used = SEL_FIRST_FREE / 8;
static void print_ring(void);
static void print_dring(void);
static void on_slice(uc_engine *e, uint64_t addr, uint32_t size, void *ud);
static int in_pm_handler;       /* a handler run to its iretd: the slice's deadline does not end it */

static void desc_pack(const desc_t *d, uint8_t out[8])
{
    uint32_t lim = d->limit, fl = d->flags & 0x7;
    if (lim > 0xFFFFF) { lim >>= 12; fl |= 8; }
    uint32_t lo = (lim & 0xFFFF) | (d->base & 0xFFFF) << 16;
    uint32_t hi = ((d->base >> 16) & 0xFF) | (uint32_t)d->access << 8 | ((lim >> 16) & 0xF) << 16 | fl << 20 | (d->base & 0xFF000000u);
    memcpy(out, &lo, 4); memcpy(out + 4, &hi, 4);
}

void cpu_desc_set(uint16_t sel, const desc_t *d)
{
    desc_pack(d, GP(ROM_GDT + (sel & ~7)));
}

void cpu_desc_get(uint16_t sel, desc_t *d)
{
    uint32_t lo = G32(ROM_GDT + (sel & ~7)), hi = G32(ROM_GDT + (sel & ~7) + 4);
    d->base = (lo >> 16) | (hi & 0xFF) << 16 | (hi & 0xFF000000u);
    d->limit = (lo & 0xFFFF) | ((hi >> 16) & 0xF) << 16;
    d->access = (hi >> 8) & 0xFF;
    d->flags = (hi >> 20) & 0xF;
    if (d->flags & 8) d->limit = d->limit << 12 | 0xFFF;
}

uint32_t cpu_desc_base(uint16_t sel)
{
    if ((sel & ~7) == 0) return 0;
    desc_t d; cpu_desc_get(sel, &d);
    return d.base;
}

int cpu_desc_alloc(int count)
{
    if ((gdt_used + count) * 8 > 0x2000) return -1;
    int first = gdt_used * 8;
    for (int i = 0; i < count; i++) {
        desc_t d = { 0, 0, 0x92, 0 };
        cpu_desc_set((uint16_t)(first + i * 8), &d);
    }
    gdt_used += count;
    return first;
}

void cpu_stop(void) { uc_emu_stop(uc); }

static void regs_in(void)
{
    uint32_t v = 0;
    uc_reg_read(uc, UC_X86_REG_EAX, &R.eax); uc_reg_read(uc, UC_X86_REG_EBX, &R.ebx);
    uc_reg_read(uc, UC_X86_REG_ECX, &R.ecx); uc_reg_read(uc, UC_X86_REG_EDX, &R.edx);
    uc_reg_read(uc, UC_X86_REG_ESI, &R.esi); uc_reg_read(uc, UC_X86_REG_EDI, &R.edi);
    uc_reg_read(uc, UC_X86_REG_EBP, &R.ebp); uc_reg_read(uc, UC_X86_REG_ESP, &R.esp);
    uc_reg_read(uc, UC_X86_REG_EIP, &R.eip); uc_reg_read(uc, UC_X86_REG_EFLAGS, &R.eflags);
    uc_reg_read(uc, UC_X86_REG_CS, &v); R.cs = v; uc_reg_read(uc, UC_X86_REG_DS, &v); R.ds = v;
    uc_reg_read(uc, UC_X86_REG_ES, &v); R.es = v; uc_reg_read(uc, UC_X86_REG_FS, &v); R.fs = v;
    uc_reg_read(uc, UC_X86_REG_GS, &v); R.gs = v; uc_reg_read(uc, UC_X86_REG_SS, &v); R.ss = v;
}

/* What the CPU held when the hook was entered. Only what a service changed
 * may be written back: writing EIP from inside a hook is a jump to Unicorn
 * and flushes its translation state. */
static regs_t R0;

static void regs_out(void)
{
    uint32_t v;
#define WB(field, reg) if (R.field != R0.field) uc_reg_write(uc, reg, &R.field)
    WB(eax, UC_X86_REG_EAX); WB(ebx, UC_X86_REG_EBX); WB(ecx, UC_X86_REG_ECX);
    WB(edx, UC_X86_REG_EDX); WB(esi, UC_X86_REG_ESI); WB(edi, UC_X86_REG_EDI);
    WB(ebp, UC_X86_REG_EBP); WB(esp, UC_X86_REG_ESP); WB(eip, UC_X86_REG_EIP);
    WB(eflags, UC_X86_REG_EFLAGS);
#undef WB
    if (R.es != R0.es) { v = R.es; uc_reg_write(uc, UC_X86_REG_ES, &v); }
    if (R.ds != R0.ds) { v = R.ds; uc_reg_write(uc, UC_X86_REG_DS, &v); }
}

int cpu_if(void)
{
    if (rm_active) return rm_if();
    uint32_t f = 0; uc_reg_read(uc, UC_X86_REG_EFLAGS, &f);
    return (f & 0x200) != 0;
}

static const char *exc_name(uint32_t n)
{
    static const char *names[] = { "divide", "debug", "nmi", "breakpoint", "overflow", "bound",
        "invalid opcode", "no coprocessor", "double fault", "", "invalid TSS", "not present",
        "stack fault", "general protection", "page fault", "", "coprocessor error" };
    return n < 17 ? names[n] : "?";
}

static void on_intr(uc_engine *e, uint32_t intno, void *ud)
{
    (void)ud;
    regs_in();
    R0 = R;
    /* A software INT leaves `cd nn` behind EIP; a fault does not. */
    int soft = R.eip >= 2 && G8(R.eip - 2) == 0xCD && G8(R.eip - 1) == (intno & 0xFF);
    if (intno < 0x20 && !soft) {
        fop("[cpu] exception %u (%s) at %#x EAX=%08x EBX=%08x ECX=%08x EDX=%08x ESP=%08x DS=%04x ES=%04x",
            intno, exc_name(intno), R.eip, R.eax, R.ebx, R.ecx, R.edx, R.esp, R.ds, R.es);
        uint32_t *sp = GP(R.esp);
        printf("  [cpu] stack:");
        for (int i = 0; i < 12; i++) printf(" %08x", sp[i]);
        printf("\n");
        print_ring();
        print_dring();
        g_finished = 1;
        uc_emu_stop(e);
        return;
    }
    io_int((uint8_t)intno);
    regs_out();
}

static uint32_t on_in(uc_engine *e, uint32_t port, int size, void *ud)
{ (void)e; (void)ud; return io_in(port, size); }
static void on_out(uc_engine *e, uint32_t port, int size, uint32_t value, void *ud)
{ (void)e; (void)ud; io_out(port, size, value); }

static void on_a000_write(uc_engine *e, uc_mem_type type, uint64_t addr, int size, int64_t value, void *ud)
{ (void)e; (void)type; (void)ud; vga_write((uint32_t)addr, size, (uint32_t)value); }

static void on_a000_read(uc_engine *e, uc_mem_type type, uint64_t addr, int size, int64_t value, void *ud)
{
    /* The read has not happened yet: put the planes' answer where the CPU
     * will fetch it from. Chained, the memory is the planes interleaved. */
    (void)e; (void)type; (void)value; (void)ud;
    uint32_t v = vga_read((uint32_t)addr, size);
    memcpy(GP((uint32_t)addr), &v, size);
}

static bool on_unmapped(uc_engine *e, uc_mem_type type, uint64_t addr, int size, int64_t value, void *ud)
{
    (void)e; (void)ud;
    regs_in();
    fop("[cpu] unmapped %s of %d bytes at %#llx (value %#llx) at %#x EAX=%08x EBX=%08x ECX=%08x EDX=%08x ESI=%08x EDI=%08x",
        type == UC_MEM_WRITE_UNMAPPED ? "write" : type == UC_MEM_READ_UNMAPPED ? "read" : "fetch",
        size, (unsigned long long)addr, (unsigned long long)value, R.eip, R.eax, R.ebx, R.ecx, R.edx, R.esi, R.edi);
    uint32_t *sp = GP(R.esp);
    printf("  [cpu] stack:");
    for (int i = 0; i < 24; i++) printf(" %08x", sp[i]);
    printf("\n");
    print_ring();
    print_dring();
    { uint32_t f = 0; uc_reg_read(uc, UC_X86_REG_EFLAGS, &f);
      fop("[cpu] rm_active=%d IF=%d ticks=%u", rm_active, (f >> 9) & 1, g_timer_ticks); }
    return false;
}

/* The last deliveries: where the guest was interrupted. */
static struct { uint8_t intno; uint32_t eip, esp, ss; } dring[16];
static int dring_pos;

static void print_dring(void)
{
    printf("  [cpu] last deliveries:");
    for (int i = 0; i < 16; i++) {
        int k = (dring_pos + i) % 16;
        if (dring[k].eip) printf(" %02x@%#x/%#x(%x)", dring[k].intno, dring[k].eip, dring[k].esp, dring[k].ss);
    }
    printf("\n");
}

int cpu_deliver(uint8_t intno)
{
    if (rm_active)
        return rm_deliver(intno);
    /* Hooked only in the real-mode table: reflected there, as DOS/4GW does. */
    if (!io_pm_vector_installed(intno))
        return rm_run_isr(intno);
    vector_t v = io_pm_vector(intno);
    uint32_t esp = 0, ss = 0, cs = 0, eip = 0, fl = 0;
    uc_reg_read(uc, UC_X86_REG_ESP, &esp); uc_reg_read(uc, UC_X86_REG_SS, &ss);
    uc_reg_read(uc, UC_X86_REG_CS, &cs); uc_reg_read(uc, UC_X86_REG_EIP, &eip);
    uc_reg_read(uc, UC_X86_REG_EFLAGS, &fl);
    dring[dring_pos % 16].intno = intno; dring[dring_pos % 16].eip = eip;
    dring[dring_pos % 16].esp = esp; dring[dring_pos % 16].ss = ss; dring_pos++;
    uint32_t base = cpu_desc_base((uint16_t)ss);
    esp -= 4; G32(base + esp) = fl;
    esp -= 4; G32(base + esp) = cs;
    esp -= 4; G32(base + esp) = eip;
    uc_reg_write(uc, UC_X86_REG_ESP, &esp);
    fl &= ~0x300u; uc_reg_write(uc, UC_X86_REG_EFLAGS, &fl);
    uint32_t nsel = v.sel; uc_reg_write(uc, UC_X86_REG_CS, &nsel);
    uc_reg_write(uc, UC_X86_REG_EIP, &v.eip);
    return 1;
}

void cpu_run_pm_handler(uint16_t sel, uint32_t eip)
{
    uint32_t esp = 0, ss = 0, fl = 0, saved_eip = 0;
    uc_reg_read(uc, UC_X86_REG_ESP, &esp); uc_reg_read(uc, UC_X86_REG_SS, &ss);
    uc_reg_read(uc, UC_X86_REG_EIP, &saved_eip); uc_reg_read(uc, UC_X86_REG_EFLAGS, &fl);
    uint32_t base = cpu_desc_base((uint16_t)ss);
    esp -= 4; G32(base + esp) = fl;
    esp -= 4; G32(base + esp) = SEL_CODE;
    esp -= 4; G32(base + esp) = STUB_PM_SENTINEL;
    uc_reg_write(uc, UC_X86_REG_ESP, &esp);
    fl &= ~0x300u; uc_reg_write(uc, UC_X86_REG_EFLAGS, &fl);
    uint32_t nsel = sel; uc_reg_write(uc, UC_X86_REG_CS, &nsel);
    uc_reg_write(uc, UC_X86_REG_EIP, &eip);
    int was = rm_active;
    rm_active = 0;
    in_pm_handler++;
    uc_err e = uc_emu_start(uc, eip, STUB_PM_SENTINEL, 0, 20000000);
    in_pm_handler--;
    rm_active = was;
    uint32_t at = 0; uc_reg_read(uc, UC_X86_REG_EIP, &at);
    if (e || at != STUB_PM_SENTINEL)
        fop("[cpu] PM handler %04x:%08x did not return (%s) at %#x", sel, eip, e ? uc_strerror(e) : "", at);
    uc_reg_write(uc, UC_X86_REG_EIP, &saved_eip);
}

/* <PREFIX>_TRACE=N: keep the last N basic-block starts, printed with a fault. */
static uint32_t *ring; static int ring_n, ring_pos;

static void on_block(uc_engine *e, uint64_t addr, uint32_t size, void *ud)
{
    (void)e; (void)size; (void)ud;
    ring[ring_pos++ % ring_n] = (uint32_t)addr;
}

static void print_ring(void)
{
    if (!ring) return;
    printf("  [cpu] last blocks:");
    for (int i = 0; i < ring_n; i++) printf(" %#x", ring[(ring_pos + i) % ring_n]);
    printf("\n");
}

/* <PREFIX>_BREAK=addr[,addr...]: print the registers and the stack when the
 * program reaches an address. */
static uint32_t breaks[16];
static int nbreaks;

/* <PREFIX>_DUMP=addr:lo:hi:file - write guest memory lo..hi to file the first
 * time the program reaches addr. */
static uint32_t dump_at, dump_lo, dump_hi; static char dump_file[512]; static int dumped;

static void on_dump(uc_engine *e, uint64_t addr, uint32_t size, void *ud)
{
    (void)e; (void)size; (void)ud;
    if (dumped || (uint32_t)addr != dump_at) return;
    dumped = 1;
    FILE *f = fopen(dump_file, "wb");
    if (f) { fwrite(GP(dump_lo), 1, dump_hi - dump_lo, f); fclose(f); }
    regs_in();
    fop("[dump] %#x..%#x -> %s at %#x ESP=%08x", dump_lo, dump_hi, dump_file, R.eip, R.esp);
}

static void on_break(uc_engine *e, uint64_t addr, uint32_t size, void *ud)
{
    (void)e; (void)size; (void)ud;
    for (int i = 0; i < nbreaks; i++) {
        if (breaks[i] != (uint32_t)addr) continue;
        regs_in();
        fop("[break] %#x EAX=%08x EBX=%08x ECX=%08x EDX=%08x ESI=%08x EDI=%08x EBP=%08x ESP=%08x",
            R.eip, R.eax, R.ebx, R.ecx, R.edx, R.esi, R.edi, R.ebp, R.esp);
        uint32_t *sp = GP(R.esp);
        printf("  [break] stack:");
        for (int k = 0; k < 16; k++) printf(" %08x", sp[k]);
        printf("\n");
    }
}

/* <PREFIX>_WATCH=lo:hi - report writes to guest memory lo..hi-1: the first from
 * each instruction, and any that stores something other than that
 * instruction's last, up to a limit. */
static void on_watch(uc_engine *e, uc_mem_type type, uint64_t addr, int size, int64_t value, void *ud)
{
    (void)e; (void)type; (void)ud;
    static struct { uint32_t eip, last, n; } seen[64];
    static int nseen;
    regs_in();
    int i = 0;
    while (i < nseen && seen[i].eip != R.eip)
        i++;
    if (i == nseen) {
        if (nseen == 64)
            return;
        seen[nseen++].eip = R.eip;
    } else if (seen[i].last == (uint32_t)value) {
        return;
    }
    seen[i].last = (uint32_t)value;
    if (++seen[i].n > 12)
        return;
    fop("[watch] %d bytes at %#x = %#x at %#x ESI=%08x EDI=%08x ECX=%08x", size, (uint32_t)addr,
        (uint32_t)value, R.eip, R.esi, R.edi, R.ecx);
    const uint32_t *sp = GP(R.esp);
    printf("  [break] stack:");
    for (int k = 0; k < 16; k++) printf(" %08x", sp[k]);
    printf("\n");
}

void backend_init(const le_t *le)
{
    g_sel_code = 0x08; g_sel_data = 0x10; g_sel_psp = 0x18; g_sel_env = 0x20;
    uc_err e = uc_open(UC_ARCH_X86, UC_MODE_32, &uc);
    if (e) die("uc_open: %s", uc_strerror(e));
    /* The same pages at the same addresses, and for the first 64 KB a
     * buffer. A store through a null pointer lands there, as under DOS/4GW
     * it lands in the vector table. */
    uc_mem_map_ptr(uc, 0, 0x10000, UC_PROT_ALL, g_low64k);
    uc_mem_map_ptr(uc, LOW_BASE, LOW_END - LOW_BASE, UC_PROT_ALL, GP(LOW_BASE));
    for (uint32_t i = 0; i < le->obj_count; i++) {
        uint32_t at = le->obj[i].base + game.load_delta, size = (le->obj[i].vsize + 0xFFF) & ~0xFFFu;
        uc_mem_map_ptr(uc, at, size, UC_PROT_ALL, GP(at));
    }
    uc_mem_map_ptr(uc, le->image_end, game.ext_bytes, UC_PROT_ALL, GP(le->image_end));

    /* The descriptor table and the four selectors the program starts with. */
    memset(GP(ROM_GDT), 0, 0x2000);
    desc_t code = { 0, 0xFFFFFFFFu, 0x9A, 0x4 }, data = { 0, 0xFFFFFFFFu, 0x92, 0x4 };
    desc_t psp = { PSP_SEG * 16, 0xFF, 0x92, 0 }, env = { ENV_SEG * 16, 0xFFFF, 0x92, 0 };
    cpu_desc_set(SEL_CODE, &code); cpu_desc_set(SEL_DATA, &data);
    cpu_desc_set(SEL_PSP, &psp); cpu_desc_set(SEL_ENV, &env);
    uc_x86_mmr gdtr = { 0, ROM_GDT, 0x2000 - 1, 0 };
    uc_reg_write(uc, UC_X86_REG_GDTR, &gdtr);
    uint32_t v;
    v = SEL_DATA; uc_reg_write(uc, UC_X86_REG_DS, &v); uc_reg_write(uc, UC_X86_REG_SS, &v);
    uc_reg_write(uc, UC_X86_REG_FS, &v); uc_reg_write(uc, UC_X86_REG_GS, &v);
    v = SEL_PSP; uc_reg_write(uc, UC_X86_REG_ES, &v);
    v = SEL_CODE; uc_reg_write(uc, UC_X86_REG_CS, &v);
    v = le->stack_top; uc_reg_write(uc, UC_X86_REG_ESP, &v);
    v = le->entry; uc_reg_write(uc, UC_X86_REG_EIP, &v);
    v = 0x202; uc_reg_write(uc, UC_X86_REG_EFLAGS, &v);
    /* Unicorn starts the x87 control word at 0: single precision, every
     * exception unmasked. */
    uint16_t cw = 0x037F; uc_reg_write(uc, UC_X86_REG_FPCW, &cw);

    /* The default handlers: EOI and iretd for IRQ 0, iretd for the rest. */
    static const uint8_t int08[] = { 0x50, 0xB0, 0x20, 0xE6, 0x20, 0x58, 0xCF };
    memcpy(GP(STUB_INT08), int08, sizeof int08);
    G8(STUB_IRET) = 0xCF;

    uc_hook h;
    uc_hook_add(uc, &h, UC_HOOK_INTR, on_intr, NULL, 1, 0);
    uc_hook_add(uc, &h, UC_HOOK_INSN, on_in, NULL, 1, 0, UC_X86_INS_IN);
    uc_hook_add(uc, &h, UC_HOOK_INSN, on_out, NULL, 1, 0, UC_X86_INS_OUT);
    uc_hook_add(uc, &h, UC_HOOK_MEM_WRITE, on_a000_write, NULL, VGA_A000, VGA_A000_END - 1);
    uc_hook_add(uc, &h, UC_HOOK_MEM_READ, on_a000_read, NULL, VGA_A000, VGA_A000_END - 1);
    uc_hook_add(uc, &h, UC_HOOK_MEM_UNMAPPED, on_unmapped, NULL, 1, 0);
    uc_hook_add(uc, &h, UC_HOOK_BLOCK, on_slice, NULL, 1, 0);
    const char *sw;
    if ((sw = game_switch("DUMP")) && sscanf(sw, "%i:%i:%i:%511s", &dump_at, &dump_lo, &dump_hi, dump_file) == 4)
        uc_hook_add(uc, &h, UC_HOOK_CODE, on_dump, NULL, dump_at, dump_at);
    uint32_t watch_lo, watch_hi;
    if ((sw = game_switch("WATCH")) && sscanf(sw, "%i:%i", &watch_lo, &watch_hi) == 2)
        uc_hook_add(uc, &h, UC_HOOK_MEM_WRITE, on_watch, NULL, watch_lo, watch_hi - 1);
    if ((sw = game_switch("TRACE"))) {
        ring_n = atoi(sw);
        ring = calloc(ring_n ? ring_n : 1, sizeof *ring);
        uc_hook_add(uc, &h, UC_HOOK_BLOCK, on_block, NULL, 1, 0);
    }
    const char *b = game_switch("BREAK");
    if (b) {
        char *copy = strdup(b), *save = NULL;
        for (char *t = strtok_r(copy, ",", &save); t && nbreaks < 16; t = strtok_r(NULL, ",", &save)) {
            breaks[nbreaks] = (uint32_t)strtoul(t, NULL, 0);
            uc_hook_add(uc, &h, UC_HOOK_CODE, on_break, NULL, breaks[nbreaks], breaks[nbreaks]);
            nbreaks++;
        }
        free(copy);
    }
}

/* Slices end when the clock says so, checked from a block hook every few
 * blocks: an instruction count costs a hook on every instruction, and
 * Unicorn's own timeout wakes too coarsely for a 140 Hz timer. */
static double slice_deadline;

static void on_slice(uc_engine *e, uint64_t addr, uint32_t size, void *ud)
{
    static unsigned n;
    (void)addr; (void)size; (void)ud;
    if (!in_pm_handler && (++n & 31) == 0 && now_seconds() >= slice_deadline)
        uc_emu_stop(e);
}

/* Unicorn runs its translation of the old bytes until told otherwise. */
void backend_mem_written(uint32_t addr, uint32_t size)
{
    if (size)
        uc_ctl_remove_cache(uc, (uint64_t)addr, (uint64_t)addr + size);
}

int backend_run(uint32_t micros)
{
    uint32_t eip;
    uc_reg_read(uc, UC_X86_REG_EIP, &eip);
    slice_deadline = now_seconds() + micros / 1e6;
    uc_err e = uc_emu_start(uc, eip, 0, 0, 0);
    if (e) {
        regs_in();
        fop("[cpu] %s at %#x", uc_strerror(e), R.eip);
        g_finished = 1;
    }
    if (g_finished)
        return 0;
    if (dpmi_pending_rm()) {
        /* The call set carry and AX in R after the hook had written the CPU. */
        uc_reg_write(uc, UC_X86_REG_EAX, &R.eax);
        uc_reg_write(uc, UC_X86_REG_EFLAGS, &R.eflags);
    }
    io_service();
    return 1;
}

void backend_before_frame(void) {}
void backend_stats(void) {}

uint32_t backend_pc(void)
{
    uint32_t eip; uc_reg_read(uc, UC_X86_REG_EIP, &eip); return eip;
}

// SPDX-License-Identifier: BSD-3-Clause
#include <Headers/plugin_start.hpp>
#include <VirtualSMCSDK/kern_vsmcapi.hpp>
#include <IOKit/IOLocks.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <sys/sysctl.h>
#include <i386/proc_reg.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <kern/clock.h>
#include <stdarg.h>
#include <IOKit/pwr_mgt/RootDomain.h>

class SensorValue final : public VirtualSMCValue {
public:
    void cache(uint16_t sample) {
        __atomic_store_n(&cached, sample, __ATOMIC_RELAXED);
    }
    uint16_t get() const { return __atomic_load_n(&cached, __ATOMIC_RELAXED); }

private:
    uint16_t cached {};
    SMC_RESULT readAccess() override {
        auto sample = __atomic_load_n(&cached, __ATOMIC_RELAXED);
        if (type == SmcKeyTypeFloat) {
            auto encoded = VirtualSMCAPI::encodeFlt(sample);
            memcpy(data, &encoded, sizeof(encoded));
        } else {
            auto encoded = VirtualSMCAPI::encodeIntSp(type, sample);
            memcpy(data, &encoded, sizeof(encoded));
        }
        return SmcSuccess;
    }
};

static int gddvHandler SYSCTL_HANDLER_ARGS;
static int perfHandler SYSCTL_HANDLER_ARGS;
static int ctlHandler SYSCTL_HANDLER_ARGS;
static int sensorHandler SYSCTL_HANDLER_ARGS;
static int limitHandler SYSCTL_HANDLER_ARGS;
static int cpuMsrHandler SYSCTL_HANDLER_ARGS;
static int acPulseHandler SYSCTL_HANDLER_ARGS;
static int ecDumpHandler SYSCTL_HANDLER_ARGS;
static int hwpBoostHandler SYSCTL_HANDLER_ARGS;
static int hwpMsHandler SYSCTL_HANDLER_ARGS;
static int hwpCountHandler SYSCTL_HANDLER_ARGS;
static int pscaleHandler SYSCTL_HANDLER_ARGS;
static int fanTimeoutHandler SYSCTL_HANDLER_ARGS;
static int pkgPowerHandler SYSCTL_HANDLER_ARGS;
static int gFanTimeout = 120;  // seconds without a fan write before manual fans go back to auto (atomic)
static bool gPscale;  // guarded by acpiLock; set at start unless -acernitropscaleoff
static bool hwpRun(int command, uint64_t *count);
// Last kLogLines messages, also sent to IOLog: OpenCore-injected kexts often miss dmesg/log show (kern.acernitro.log).
static constexpr unsigned kLogLines = 24, kLogWidth = 160;
static char gLog[kLogLines][kLogWidth];
static unsigned gLogNext;
static IOSimpleLock *gLogLock;
extern bool ADDPR(startSuccess);
extern int gLiluAccess, gLiluShouldLoad;
extern uint64_t gLiluStartNs;
bool acernitroOwnGates();

static void acLog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void acLog(const char *fmt, ...) {
    char line[kLogWidth];
    uint64_t abs, ns;
    clock_get_uptime(&abs);
    absolutetime_to_nanoseconds(abs, &ns);
    int head = snprintf(line, sizeof(line), "[%5llu.%01llu s] ", ns / 1000000000ULL, (ns / 100000000ULL) % 10);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line + head, sizeof(line) - head, fmt, ap);
    va_end(ap);
    IOLog("%s", line + head);
    if (!gLogLock) return;
    IOSimpleLockLock(gLogLock);
    strlcpy(gLog[gLogNext], line, kLogWidth);
    gLogNext = (gLogNext + 1) % kLogLines;
    IOSimpleLockUnlock(gLogLock);
}
static int logHandler SYSCTL_HANDLER_ARGS;
static int tauHandler SYSCTL_HANDLER_ARGS;
class SMCAcerNitro;
static int gddvLocked(SMCAcerNitro *self);
static int autoPerfHandler SYSCTL_HANDLER_ARGS;
static int mmioLimit(bool shortTerm);
static int64_t msrLimit(int id);
enum { PL1_MSR, PL2_MSR, PL1_MMIO, PL2_MMIO, PERF_STATUS, PERF_LOG,
    PSYS_PL1, PSYS_PL2, PSYS_PL1_ENABLE, PSYS_PL2_ENABLE, PL4,
    PKG_PL1_ENABLE, PKG_PL2_ENABLE, PKG_LOCK, ACTP_RAW, BTST_BIT, BATTERY_STATE, IDPF, CAUM };
enum { CORE_REASONS = 0x64F, GFX_REASONS = 0x6B0, RING_REASONS = 0x6B1 };
enum { C_MODE, C_FAN, C_FANCPU, C_FANGPU, C_BATT, C_USB, C_KB, C_COUNT };
SYSCTL_NODE(_kern, OID_AUTO, acernitro, CTLFLAG_RW, nullptr, "Acer Nitro");
#define ACER_CTL(name, id, descr) \
    SYSCTL_PROC(_kern_acernitro, OID_AUTO, name, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED, \
        nullptr, id, ctlHandler, "I", descr)
#define ACER_SENSOR(name, id, descr) \
    SYSCTL_PROC(_kern_acernitro, OID_AUTO, name, CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_LOCKED, \
        nullptr, id, sensorHandler, "I", descr)
SYSCTL_PROC(_kern_acernitro, OID_AUTO, perf, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
    nullptr, 0, perfHandler, "I", "Manual performance profile");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, gddv, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
    nullptr, 0, gddvHandler, "I", "Write 1 to evaluate IETM.GDDV once");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, acpulse, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
    nullptr, 0, acPulseHandler, "I", "Write 1: tell macOS the adapter left and came back (only on AC)");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, hwpboost, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
    nullptr, 0, hwpBoostHandler, "I", "1: keep HWP_REQUEST desired=0 EPP=0 on every core (timer, min/max kept); 0: stop and restore");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, hwpboost_ms, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
    nullptr, 0, hwpMsHandler, "I", "hwpboost re-apply interval, 250-10000 ms");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, hwpboost_count, CTLTYPE_QUAD | CTLFLAG_RD | CTLFLAG_LOCKED,
    nullptr, 0, hwpCountHandler, "Q", "Cores re-written by hwpboost since boot (macOS overwrote them)");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, log, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
    nullptr, 0, logHandler, "A", "Last kext messages, seconds since boot");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, pl1_msr_tau_ms, CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_LOCKED,
    nullptr, 0, tauHandler, "I", "MSR 0x610 PL1 time window, ms");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, pl1_mmio_tau_ms, CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_LOCKED,
    nullptr, 1, tauHandler, "I", "MMIO 0x59A0 PL1 time window, ms");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, pl1_msr_raw, CTLTYPE_QUAD | CTLFLAG_RD | CTLFLAG_LOCKED,
    nullptr, 2, tauHandler, "Q", "MSR 0x610 raw");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, pl1_mmio_raw, CTLTYPE_QUAD | CTLFLAG_RD | CTLFLAG_LOCKED,
    nullptr, 3, tauHandler, "Q", "MMIO 0x59A0/0x59A4 raw");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, fan_timeout, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
    nullptr, 0, fanTimeoutHandler, "I", "Seconds without a fan write before max or manual fans go back to auto, 10-300");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, pkg_mw, CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_LOCKED,
    nullptr, 0, pkgPowerHandler, "I", "CPU package power, mW, averaged since the previous read (-1 on the first)");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, pscale, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
    nullptr, 0, pscaleHandler, "I", "1: hwpboost also raises the P-core HWP max to 58 (capped by 0x771); 0: off");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, autoperf, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_LOCKED,
    nullptr, 0, autoPerfHandler, "I", "1: on AC, boot (+20 s), wake and cable (+3 s) run GDDV/mode 1/mode 4/hwpboost; 0: off");
ACER_CTL(mode, C_MODE, "Profile: 0 quiet, 1 balanced, 4 performance");
ACER_CTL(fan, C_FAN, "Fans: 0 auto, 1 max, 2 manual (back to auto after fan_timeout s)");
ACER_CTL(fan_cpu, C_FANCPU, "Manual CPU fan percent (0 auto, 1-29 becomes 30)");
ACER_CTL(fan_gpu, C_FANGPU, "Manual GPU fan percent (0 auto, 1-29 becomes 30)");
ACER_CTL(battlimit, C_BATT, "Battery limit 80 percent: 0/1");
ACER_CTL(usbcharge, C_USB, "USB charging when off: 0/10/20/30");
ACER_CTL(kbtimeout, C_KB, "Keyboard backlight 30 s timeout: 0/1");
ACER_SENSOR(fan0_rpm, 0, "CPU fan RPM");
ACER_SENSOR(fan1_rpm, 1, "GPU fan RPM");
ACER_SENSOR(cpu_temp, 3, "CPU temperature, C");
ACER_SENSOR(gpu_temp, 2, "GPU temperature, C");
ACER_SENSOR(ac, 4, "AC adapter: 1 plugged");
#define ACER_LIMIT(name, id, descr) \
    SYSCTL_PROC(_kern_acernitro, OID_AUTO, name, CTLTYPE_INT | CTLFLAG_RD | CTLFLAG_LOCKED, \
        nullptr, id, limitHandler, "I", descr)
ACER_LIMIT(pl1_msr, PL1_MSR, "MSR sustained package limit, W");
ACER_LIMIT(pl2_msr, PL2_MSR, "MSR short package limit, W");
ACER_LIMIT(pl1_mmio, PL1_MMIO, "MMIO sustained package limit, W");
ACER_LIMIT(pl2_mmio, PL2_MMIO, "MMIO short package limit, W");
#define ACER_REASON(name, msr, descr) \
    SYSCTL_PROC(_kern_acernitro, OID_AUTO, name, CTLTYPE_QUAD | CTLFLAG_RD | CTLFLAG_LOCKED, \
        nullptr, msr, limitHandler, "Q", descr)
ACER_REASON(perf_limit_reasons, CORE_REASONS, "Core performance limit reasons, raw MSR");
ACER_REASON(gfx_perf_limit_reasons, GFX_REASONS, "Graphics performance limit reasons, raw MSR");
ACER_REASON(ring_perf_limit_reasons, RING_REASONS, "Ring performance limit reasons, raw MSR");
ACER_LIMIT(perf_limit_status, PERF_STATUS, "Core performance limit status, bits 15:0");
ACER_LIMIT(perf_limit_log, PERF_LOG, "Core performance limit log, bits 31:16");
ACER_LIMIT(psys_pl1, PSYS_PL1, "Programmed platform long-term limit, W");
ACER_LIMIT(psys_pl2, PSYS_PL2, "Programmed platform short-term limit, W");
ACER_LIMIT(psys_pl1_enable, PSYS_PL1_ENABLE, "Platform PL1 enable bit");
ACER_LIMIT(psys_pl2_enable, PSYS_PL2_ENABLE, "Platform PL2 enable bit");
ACER_LIMIT(pl4, PL4, "Package peak power limit, W");
ACER_LIMIT(pl1_msr_enable, PKG_PL1_ENABLE, "Package PL1 enable bit");
ACER_LIMIT(pl2_msr_enable, PKG_PL2_ENABLE, "Package PL2 enable bit");
ACER_LIMIT(pkg_msr_lock, PKG_LOCK, "Package power limit lock bit");
ACER_LIMIT(idpf, IDPF, "EC DPTF flag, raw byte");
ACER_LIMIT(caum, CAUM, "EC mode, raw byte");
ACER_LIMIT(actp_raw, ACTP_RAW, "EC ACTP byte, raw");
ACER_LIMIT(btst, BTST_BIT, "EC power source bit returned by GGSI");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, cpu_msrs, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
    nullptr, 0, cpuMsrHandler, "A", "Per-CPU HWP/EPB/PERF MSRs and APERF/MPERF frequency, read-only");
SYSCTL_PROC(_kern_acernitro, OID_AUTO, ec_dump, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
    nullptr, 0, ecDumpHandler, "A", "EC window 0xFE708500, 256 bytes hex, read-only");
ACER_LIMIT(battery_state, BATTERY_STATE, "EC battery state: 0 idle/absent, 1 discharging, 2 charging");
static sysctl_oid *const controlOids[] {&sysctl__kern_acernitro_fan_timeout, &sysctl__kern_acernitro_pscale, &sysctl__kern_acernitro_autoperf, &sysctl__kern_acernitro_hwpboost, &sysctl__kern_acernitro_hwpboost_ms, &sysctl__kern_acernitro_acpulse, &sysctl__kern_acernitro_gddv, &sysctl__kern_acernitro_perf, &sysctl__kern_acernitro_mode,
    &sysctl__kern_acernitro_fan, &sysctl__kern_acernitro_fan_cpu, &sysctl__kern_acernitro_fan_gpu,
    &sysctl__kern_acernitro_battlimit,
    &sysctl__kern_acernitro_usbcharge, &sysctl__kern_acernitro_kbtimeout};
static sysctl_oid *const sensorOids[] {&sysctl__kern_acernitro_idpf, &sysctl__kern_acernitro_caum,
    &sysctl__kern_acernitro_fan0_rpm, &sysctl__kern_acernitro_fan1_rpm,
    &sysctl__kern_acernitro_cpu_temp, &sysctl__kern_acernitro_gpu_temp, &sysctl__kern_acernitro_ac,
    &sysctl__kern_acernitro_pl1_msr, &sysctl__kern_acernitro_pl2_msr,
    &sysctl__kern_acernitro_pl1_mmio, &sysctl__kern_acernitro_pl2_mmio,
    &sysctl__kern_acernitro_perf_limit_reasons, &sysctl__kern_acernitro_perf_limit_status,
    &sysctl__kern_acernitro_perf_limit_log, &sysctl__kern_acernitro_gfx_perf_limit_reasons,
    &sysctl__kern_acernitro_ring_perf_limit_reasons, &sysctl__kern_acernitro_psys_pl1,
    &sysctl__kern_acernitro_psys_pl2, &sysctl__kern_acernitro_psys_pl1_enable,
    &sysctl__kern_acernitro_psys_pl2_enable, &sysctl__kern_acernitro_pl4,
    &sysctl__kern_acernitro_pl1_msr_enable, &sysctl__kern_acernitro_pl2_msr_enable,
    &sysctl__kern_acernitro_pkg_msr_lock, &sysctl__kern_acernitro_actp_raw,
    &sysctl__kern_acernitro_btst, &sysctl__kern_acernitro_battery_state, &sysctl__kern_acernitro_cpu_msrs, &sysctl__kern_acernitro_ec_dump, &sysctl__kern_acernitro_hwpboost_count, &sysctl__kern_acernitro_pkg_mw,
    &sysctl__kern_acernitro_pl1_msr_tau_ms, &sysctl__kern_acernitro_pl1_mmio_tau_ms, &sysctl__kern_acernitro_pl1_msr_raw, &sysctl__kern_acernitro_pl1_mmio_raw};
static bool perfClaimed;
static bool gLogRegistered;
// The node and kern.acernitro.log come up first and stay, so a failed start can still be read.
// ponytail: never unregistered; an OpenCore-injected kext is not unloaded.
static void logEarly() {
    if (!gLogLock) gLogLock = IOSimpleLockAlloc();
    if (__atomic_test_and_set(&gLogRegistered, __ATOMIC_ACQUIRE)) return;
    sysctl_register_oid(&sysctl__kern_acernitro);
    sysctl_register_oid(&sysctl__kern_acernitro_log);
}

static bool acpiStringEquals(IOACPIPlatformDevice *dev, const char *method, const char *value) {
    OSObject *result = nullptr;
    auto rc = dev->evaluateObject(method, &result);
    auto str = OSDynamicCast(OSString, result);
    bool matches = rc == kIOReturnSuccess && str && str->isEqualTo(value);
    OSSafeReleaseNULL(result);
    return matches;
}

struct Reply {
    uint8_t b[8] {};   // first 8 bytes of a buffer reply
    unsigned len {};   // buffer length copied (0 = none)
    bool isInt {};
    uint64_t num {};   // integer reply
    // Linux reads 4- and 8-byte buffers as little-endian u32/u64; zero padding gives the same.
    uint64_t value() const { if (isInt) return num; uint64_t v; memcpy(&v, b, 8); return v; }
};

// Evaluates WMID.<method>(0, id, buffer) with the 8-byte little-endian input Linuwu Sense sends.
// Every caller holds SMCAcerNitro::acpiLock, the single lock that serializes ACPI calls.
static IOReturn wmid(const char *method, unsigned id, uint64_t in, Reply &reply, bool log = true) {
    auto plane = IORegistryEntry::getPlane("IOACPIPlane");
    if (!plane) return kIOReturnNotFound;
    auto iter = IORegistryIterator::iterateOver(plane, kIORegistryIterateRecursively);
    if (!iter) return kIOReturnNoMemory;
    IOReturn rc = kIOReturnNotFound;
    while (auto entry = iter->getNextObject()) {
        auto dev = OSDynamicCast(IOACPIPlatformDevice, entry);
        if (!dev || strcmp(entry->getName(plane), "WMID") ||
            !acpiStringEquals(dev, "_HID", "PNP0C14") || !acpiStringEquals(dev, "_UID", "APGe"))
            continue;
        OSObject *result = nullptr;
        OSObject *args[] {OSNumber::withNumber(0ULL, 32), OSNumber::withNumber(id, 32),
            OSData::withBytes(&in, sizeof(in))};
        rc = args[0] && args[1] && args[2] ? dev->evaluateObject(method, &result, args, 3)
                                           : kIOReturnNoMemory;
        for (auto arg : args) OSSafeReleaseNULL(arg);
        auto bytes = OSDynamicCast(OSData, result);
        auto number = OSDynamicCast(OSNumber, result);
        if (rc == kIOReturnSuccess && bytes && bytes->getLength()) {
            reply.len = bytes->getLength() < sizeof(reply.b) ? bytes->getLength() : sizeof(reply.b);
            memcpy(reply.b, bytes->getBytesNoCopy(), reply.len);
        } else if (rc == kIOReturnSuccess && number) {
            reply.isInt = true;
            reply.num = number->unsigned64BitValue();
        }
        OSSafeReleaseNULL(result);
        break;
    }
    iter->release();
    if (log) SYSLOG("acernitro", "%s id=%u in=0x%llx rc=0x%x reply=0x%llx", method, id, in, rc, reply.value());
    return rc;
}

class EXPORT SMCAcerNitro : public IOService {
    OSDeclareDefaultStructors(SMCAcerNitro)
    VirtualSMCAPI::Plugin plugin {xStringify(PRODUCT_NAME),
        parseModuleVersion(xStringify(MODULE_VERSION)), VirtualSMCAPI::Version};
    SensorValue *values[4] {};
    IOMemoryMap *mapping {};
    IOMemoryMap *embx {};

    int embxByte(unsigned offset) const {
        if (!embx) return -1;
        return reinterpret_cast<const volatile uint8_t *>(embx->getVirtualAddress())[offset];
    }
    IOTimerEventSource *timer {};
    IOWorkLoop *loop {};
    // Locking: `lock` guards powered/timer and is only held for the EC sample and timer calls.
    // `acpiLock` serializes every ACPI call and the control state below. Order is acpiLock -> lock; the
    // timer tick never holds `lock` while taking acpiLock (it only try-locks it, after releasing `lock`).
    IOLock *lock {};
    IOLock *acpiLock {};
    IONotifier *notifier {};
    bool attached {}, powered {}, pmStarted {};
    int lastAc {-1};  // work loop only: AC bit seen by the previous tick
    friend int gddvHandler SYSCTL_HANDLER_ARGS;
    friend int acPulseHandler SYSCTL_HANDLER_ARGS;
    friend int ecDumpHandler SYSCTL_HANDLER_ARGS;
    friend int hwpBoostHandler SYSCTL_HANDLER_ARGS;
    friend int hwpMsHandler SYSCTL_HANDLER_ARGS;
    friend int gddvLocked(SMCAcerNitro *self);
    friend int autoPerfHandler SYSCTL_HANDLER_ARGS;
    friend int tauHandler SYSCTL_HANDLER_ARGS;
    friend int pscaleHandler SYSCTL_HANDLER_ARGS;
    IOTimerEventSource *autoTimer {};
    bool autoPerf {};      // guarded by acpiLock; false with -acernitroautooff
    int autoStep {};       // 1: GDDV if needed + mode 1; 2: mode 4 + hwpboost; 3: hwpboost retry; then report
    enum : int { EV_BOOT = 1, EV_WAKE = 2, EV_AC = 4 };
    int autoWhy {};        // events folded into the pending sequence; cleared when it ends
    int autoRetry {};
    bool slept {};         // set by a real sleep (setPowerState 0); only then is power-on a wake

    void whyText(char *out, size_t size) const {
        snprintf(out, size, "%s%s%s%s%s", autoWhy & EV_BOOT ? "boot" : "",
            (autoWhy & EV_BOOT) && (autoWhy & (EV_WAKE | EV_AC)) ? "+" : "", autoWhy & EV_WAKE ? "wake" : "",
            (autoWhy & EV_WAKE) && (autoWhy & EV_AC) ? "+" : "", autoWhy & EV_AC ? "ac" : "");
    }

    // Callers hold acpiLock or run before sysctls exist. Runs on the work loop, never on the PM thread.
    // Events that land while a sequence is pending merge into it: one sequence, restarted from step 1.
    void autoSchedule(uint32_t ms, int why) {
        autoWhy |= why; autoStep = 1; autoRetry = 0;
        autoTimer->setTimeoutMS(ms);
    }

    static void autoTick(OSObject *owner, IOTimerEventSource *sender) {
        auto self = static_cast<SMCAcerNitro *>(owner);
        IOLockLock(self->acpiLock);
        if (!self->autoPerf || !self->powered) { self->autoStep = 0; IOLockUnlock(self->acpiLock); return; }
        char why[16];
        self->whyText(why, sizeof(why));
        if (!__atomic_load_n(&self->ac, __ATOMIC_RELAXED)) {
            acLog("acernitro: autoperf %s: on battery, skipped\n", why);
            self->autoStep = 0; self->autoWhy = 0; IOLockUnlock(self->acpiLock); return;
        }
        if (self->autoStep == 1) {
            // IDPF stays 0x55 across sleep (the _PTS/_WAK pair saves and restores it), so GDDV only runs when it is not.
            if (self->embxByte(0xD2) != 0x55 && !checkKernelArgument("-acernitrogddvoff")) gddvLocked(self);
            self->ctlWrite(C_MODE, 1);
            self->autoStep = 2;
            sender->setTimeoutMS(2000);
        } else {
            if (self->autoStep == 2) self->ctlWrite(C_MODE, 4);
            bool hwpWanted = !checkKernelArgument("-acernitrohwpoff");
            if (hwpWanted) {
                if (!self->hwpOn && hwpRun(1, nullptr)) self->hwpOn = true;
                if (self->hwpOn) self->hwpTimer->setTimeoutMS(self->hwpMs);
            }
            // Early in boot XCPM has not enabled HWP yet (IA32_PM_ENABLE bit 0 = 0), so the boost touches no core.
            // Retry every 2 s for up to 60 s instead of reporting hwpboost=0.
            if (hwpWanted && !self->hwpOn && self->autoRetry < 30) {
                self->autoRetry++; self->autoStep = 3;
                sender->setTimeoutMS(2000);
                IOLockUnlock(self->acpiLock);
                return;
            }
            // ponytail: checks the MSR PL1 only; the field test ran 35 W with pl1_msr=55 and pl1_mmio=25.
            int msr = static_cast<int>(msrLimit(PL1_MSR)), mmio = mmioLimit(false);
            acLog("acernitro: autoperf %s: pl1_msr=%d W pl1_mmio=%d W idpf=%d hwpboost=%d pscale=%d%s%s\n", why, msr,
                mmio, self->embxByte(0xD2), self->hwpOn, gPscale, msr >= 55 ? "" : " (pl1_msr did not reach 55 W)",
                hwpWanted && !self->hwpOn ? " (HWP not enabled after 60 s)" : "");
            self->autoStep = 0; self->autoWhy = 0;
        }
        IOLockUnlock(self->acpiLock);
    }
    friend int hwpCountHandler SYSCTL_HANDLER_ARGS;
    IOTimerEventSource *hwpTimer {};
    bool hwpOn {};            // guarded by acpiLock
    uint32_t hwpMs {1000};    // guarded by acpiLock
    uint64_t hwpCount {};     // atomic

    // Re-applies desired=0/EPP=0 on cores macOS rewrote. try-lock: a busy sysctl just delays it one interval.
    static void hwpTick(OSObject *owner, IOTimerEventSource *sender) {
        auto self = static_cast<SMCAcerNitro *>(owner);
        if (!IOLockTryLock(self->acpiLock)) { sender->setTimeoutMS(250); return; }
        if (self->hwpOn && self->powered) {
            hwpRun(1, &self->hwpCount);
            sender->setTimeoutMS(self->hwpMs);
        }
        IOLockUnlock(self->acpiLock);
    }
    friend int limitHandler SYSCTL_HANDLER_ARGS;
    friend int perfHandler SYSCTL_HANDLER_ARGS;
    friend int ctlHandler SYSCTL_HANDLER_ARGS;
    friend int sensorHandler SYSCTL_HANDLER_ARGS;
    int lastStatus {-1};
    bool perfRegistered {};
    uint8_t ac {};
    int last[C_COUNT] {-1, -1, -1, -1, -1, -1, -1};  // last value written (mode, usbcharge, kbtimeout)
    int fanMode {}, fanCpu {}, fanGpu {};  // 0 auto, 1 max, 2 manual; percent per fan (0 = that fan auto)
    int fanIdle {};  // seconds (ticks) since the last fan write while manual
    IOPMPowerState states[2] {
        {kIOPMPowerStateVersion1},
        {kIOPMPowerStateVersion1, kIOPMDeviceUsable | kIOPMPowerOn, kIOPMPowerOn, kIOPMPowerOn}
    };

    bool addSensor(unsigned index, SMC_KEY key, SMC_KEY_TYPE type) {
        auto sensor = new SensorValue;
        if (!sensor) return false;
        auto value = type == SmcKeyTypeFloat
            ? VirtualSMCAPI::valueWithFlt(0, sensor)
            : VirtualSMCAPI::valueWithSp(0, type, sensor);
        if (!VirtualSMCAPI::addKey(key, plugin.data, value)) return false;
        values[index] = sensor;
        return true;
    }

    bool sample() {
        auto bytes = reinterpret_cast<const volatile uint8_t *>(mapping->getVirtualAddress());
        constexpr unsigned offsets[] {0x5C, 0x6A};
        bool valid = true;
        for (unsigned i = 0; i < arrsize(offsets); ++i) {
            auto offset = offsets[i];
            uint8_t high = bytes[offset];
            uint16_t rpm = (high << 8) | bytes[offset + 1];
            if (high == bytes[offset] && rpm <= 10000)
                values[i]->cache(rpm);
            else
                valid = false;
        }
        __atomic_store_n(&ac, bytes[0x40] & 1, __ATOMIC_RELAXED);  // AC adapter bit, same read-only mapping
        uint8_t gpu = bytes[0x59];
        if (gpu <= 110) values[2]->cache(gpu);
        else valid = false;
        uint8_t cpu = bytes[0x58];  // CTMP: CPU temperature as the EC sees it
        if (cpu <= 110) values[3]->cache(cpu);
        else valid = false;
        return valid;
    }

    static void tick(OSObject *owner, IOTimerEventSource *sender) {
        auto self = static_cast<SMCAcerNitro *>(owner);
        IOLockLock(self->lock);
        if (self->powered) {
            self->sample();
            sender->setTimeoutMS(1000);
        }
        IOLockUnlock(self->lock);
        self->watchdog();
        // Cable plugged in (EC AC bit 0 -> 1, read by sample() above): run the autoperf sequence 3 s later.
        // try-lock keeps the order acpiLock -> lock; if busy, lastAc stays and the next tick retries.
        int now = __atomic_load_n(&self->ac, __ATOMIC_RELAXED);
        if (now != self->lastAc && self->acpiLock && IOLockTryLock(self->acpiLock)) {
            if (self->lastAc == 0 && now == 1 && self->autoPerf && self->powered) {
                acLog("acernitro: AC plugged in, autoperf in 3 s\n");
                self->autoSchedule(3000, EV_AC);
            }
            self->lastAc = now;
            IOLockUnlock(self->acpiLock);
        }
    }

    // Max and manual fans revert to auto after fan_timeout (default 120) s without a fan write. Runs on the work loop after `lock` is
    // released; try-lock so a busy sysctl call (which may sleep) never stalls the loop. Retries next tick.
    void watchdog() {
        if (!__atomic_load_n(&fanMode, __ATOMIC_RELAXED) ||
            __atomic_add_fetch(&fanIdle, 1, __ATOMIC_RELAXED) < __atomic_load_n(&gFanTimeout, __ATOMIC_RELAXED) ||
            !IOLockTryLock(acpiLock))
            return;
        if (fanMode && fanIdle >= __atomic_load_n(&gFanTimeout, __ATOMIC_RELAXED)) revertFan("watchdog");
        IOLockUnlock(acpiLock);
    }

    // Linuwu acer_set_fan_speed, same method ids and values: behavior 14, speed 16, speed = pct*256 | fan index.
    static IOReturn fanBehavior(uint64_t v) { Reply r; return wmid("WMBH", 14, v, r); }
    static IOReturn fanSpeed(int pct, unsigned index) {
        Reply r;
        return wmid("WMBH", 16, (((pct * 25600) / 100) & 0xFF00) + index, r);
    }
    static IOReturn fanApply(int cpu, int gpu) {
        if (cpu == 100 && gpu == 100) return fanBehavior(0x820009);  // max
        if (!cpu && !gpu) return fanBehavior(0x410009);              // auto
        if (!cpu) return fanBehavior(0x10001) ?: fanBehavior(0xC00008) ?: fanSpeed(gpu, 4);  // GPU only
        if (!gpu) return fanBehavior(0x400008) ?: fanBehavior(0x30001) ?: fanSpeed(cpu, 1);  // CPU only
        return fanBehavior(0xC30009) ?: fanSpeed(cpu, 1) ?: fanSpeed(gpu, 4);                // both
    }

    // Callers hold acpiLock.
    int fanSet(int mode) {
        IOReturn rc = fanApply(mode == 1 ? 100 : 0, mode == 1 ? 100 : 0);
        if (mode == 2) rc = fanApply(fanCpu, fanGpu);
        __atomic_store_n(&fanIdle, 0, __ATOMIC_RELAXED);
        if (rc) {
            if (mode) fanApply(0, 0);  // do not leave half-applied settings
            mode = 0;
        }
        __atomic_store_n(&fanMode, mode, __ATOMIC_RELAXED);
        return rc ? EIO : 0;
    }

    void revertFan(const char *why) {
        if (!fanMode) return;
        acLog("acernitro: fan %s -> auto: %s (fan_timeout %d s)\n", fanMode == 1 ? "max" : "manual", why,
              __atomic_load_n(&gFanTimeout, __ATOMIC_RELAXED));
        fanSet(0);
    }

    // Callers hold acpiLock. Reads fall back to the last written value when the firmware reply is not understood.
    int ctlRead(unsigned id) {
        Reply r;
        auto query = [&](const char *method, unsigned mid, uint64_t in) {
            return __atomic_load_n(&powered, __ATOMIC_RELAXED) &&
                wmid(method, mid, in, r, false) == kIOReturnSuccess;
        };
        switch (id) {
        case C_FAN: return fanMode;
        case C_FANCPU: return fanCpu;
        case C_FANGPU: return fanGpu;
        case C_BATT:  // WMBE 20 (battery 1, query 1): byte 3 = health (80% limit)
            return query("WMBE", 20, 0x0101) && r.len == 8 ? r.b[3] : -1;
        case C_USB:
            if (query("WMAA", 2, 0x4)) {
                auto v = r.value();
                if (v == 663296 || v == 659200 || v == 1314560 || v == 1969920)
                    return v == 663296 ? 0 : v == 659200 ? 10 : v == 1314560 ? 20 : 30;
            }
            break;
        case C_KB:
            if (query("WMAA", 2, 0x88401)) {
                auto v = r.value();
                if (v == 0x1E0000080000ULL || v == 0x80000) return v != 0x80000;
            }
            break;
        }
        return last[id];  // ponytail: mode has no firmware getter used here; usb/kb fall back when unrecognized
    }

    // Callers hold acpiLock. Returns an errno.
    int ctlWrite(unsigned id, int v) {
        const char *method = "WMBH";
        unsigned mid = 0x16;
        uint64_t in = 0;
        bool valid = false;
        switch (id) {
        case C_MODE:  // Linuwu platform_profile: 0x0B then the mode byte
            valid = v == 0 || v == 1 || v == 4;
            in = ((uint64_t)v << 8) | 0x0B;
            break;
        case C_BATT:  // Linuwu battery_health_set: battery 1, function mask 1 (health), state 0/1
            valid = v == 0 || v == 1;
            method = "WMBE"; mid = 21;
            in = 1ULL | (1ULL << 8) | ((uint64_t)v << 16);
            break;
        case C_USB:
            valid = v == 0 || v == 10 || v == 20 || v == 30;
            method = "WMAA"; mid = 1;
            in = v == 0 ? 663300 : v == 10 ? 659204 : v == 20 ? 1314564 : 1969924;
            break;
        case C_KB:
            valid = v == 0 || v == 1;
            method = "WMAA"; mid = 1;
            in = v ? 0x1E0000088402ULL : 0x88402ULL;
            break;
        default:  // fan, fan_cpu, fan_gpu
            valid = id == C_FAN ? v >= 0 && v <= 2 : v >= 0 && v <= 100;
            break;
        }
        if (!valid) return EINVAL;
        if (!__atomic_load_n(&powered, __ATOMIC_RELAXED)) return EIO;
        if (id == C_FAN) return fanSet(v);
        if (id == C_FANCPU || id == C_FANGPU) {
            // Safety floor: a manual fan below 30 percent could let the machine overheat, so 1-29 becomes 30.
            // 0 keeps Linuwu's meaning "this fan stays auto".
            (id == C_FANCPU ? fanCpu : fanGpu) = v && v < 30 ? 30 : v;
            return fanMode == 2 ? fanSet(2) : (fanIdle = 0);
        }
        Reply r;
        if (wmid(method, mid, in, r)) return EIO;
        last[id] = v;
        return 0;
    }

    static bool submit(void *target, void *, IOService *service, IONotifier *) {
        auto self = static_cast<SMCAcerNitro *>(target);
        auto status = service->callPlatformFunction(VirtualSMCAPI::SubmitPlugin, true,
            self, &self->plugin, nullptr, nullptr);
        if (status == kIOReturnSuccess) {
            DBGLOG("acernitro", "published sensors");
            return true;
        }
        if (status != kIOReturnUnsupported) SYSLOG("acernitro", "submit failed: %x", status);
        return false;
    }

    void shutdown() {
        if (perfRegistered) {
            for (auto oid : controlOids) { sysctl_unregister_oid(oid); oid->oid_arg1 = nullptr; }
            for (auto oid : sensorOids) { sysctl_unregister_oid(oid); oid->oid_arg1 = nullptr; }
            perfRegistered = false;
            __atomic_clear(&perfClaimed, __ATOMIC_RELEASE);
        }
        if (notifier) { notifier->remove(); notifier = nullptr; }
        if (pmStarted) { PMstop(); pmStarted = false; }
        if (attached) {
            IOLockLock(lock);
            powered = false;
            timer->cancelTimeout();
            IOLockUnlock(lock);
            hwpTimer->cancelTimeout();
            autoTimer->cancelTimeout();
            loop->removeEventSource(timer);
            loop->removeEventSource(hwpTimer);
            loop->removeEventSource(autoTimer);
            attached = false;
        }
        if (acpiLock && hwpOn) { IOLockLock(acpiLock); hwpOn = false; hwpRun(0, nullptr); IOLockUnlock(acpiLock); }
        OSSafeReleaseNULL(hwpTimer);
        OSSafeReleaseNULL(autoTimer);
        OSSafeReleaseNULL(timer);
        OSSafeReleaseNULL(loop);
        OSSafeReleaseNULL(embx);
        OSSafeReleaseNULL(mapping);
        if (acpiLock) {
            IOLockLock(acpiLock);
            revertFan("stop");
            IOLockUnlock(acpiLock);
            IOLockFree(acpiLock);
            acpiLock = nullptr;
        }
        if (lock) { IOLockFree(lock); lock = nullptr; }
    }

public:
    IOService *probe(IOService *provider, SInt32 *score) override {
        logEarly();
        acLog("acernitro: probe %s\n", provider ? provider->getName() : "?");
        return IOService::probe(provider, score);
    }

    bool start(IOService *provider) override {
        logEarly();
        // The kmod start routine runs before IOKit instantiates the class; wait (max 5 s) in case it has not.
        for (int i = 0; i < 100 && !__atomic_load_n(&gLiluStartNs, __ATOMIC_ACQUIRE); i++) IOSleep(50);
        acLog("acernitro: lilu kmod start %llu ms, requestAccess %d, shouldLoad %d, startSuccess %d\n",
              gLiluStartNs / 1000000ULL, gLiluAccess, gLiluShouldLoad, ADDPR(startSuccess));
        if (!ADDPR(startSuccess)) {
            // shouldLoad ran and refused (disabled by boot-arg or wrong macOS): respect it.
            if (gLiluShouldLoad != -1) { acLog("acernitro: start failed: Lilu refused (%d)\n", gLiluShouldLoad); return false; }
            // Handshake never got that far (TooLate/Offline/not run): apply the same gates ourselves.
            if (!acernitroOwnGates()) { acLog("acernitro: start skipped: disabled by boot-arg or macOS version\n"); return false; }
            acLog("acernitro: Lilu handshake missed (%d), own gates passed, starting anyway\n", gLiluAccess);
        }
        if (!IOService::start(provider)) { acLog("acernitro: start failed: IOService::start\n"); return false; }
        auto descriptor = IOMemoryDescriptor::withPhysicalAddress(0xFE708500ULL, 256, kIODirectionIn);
        if (descriptor) {
            mapping = descriptor->map(kIOMapReadOnly | kIOMapInhibitCache);
            descriptor->release();
        }
        if (!mapping) { acLog("acernitro: start failed: EC window 0xFE708500 not mapped\n"); goto failed; }
        descriptor = IOMemoryDescriptor::withPhysicalAddress(0xFE708A00ULL, 256, kIODirectionIn);
        if (descriptor) {
            embx = descriptor->map(kIOMapReadOnly | kIOMapInhibitCache);
            descriptor->release();
        }
        {
            // Optional: a key VirtualSMC refuses is logged and skipped, the rest of the kext still comes up.
            bool keys[] {
                addSensor(0, SMC_MAKE_IDENTIFIER('F','0','A','c'), SmcKeyTypeFloat),
                VirtualSMCAPI::addKey(SMC_MAKE_IDENTIFIER('F','0','M','n'), plugin.data, VirtualSMCAPI::valueWithFlt(0)),
                VirtualSMCAPI::addKey(SMC_MAKE_IDENTIFIER('F','0','M','x'), plugin.data, VirtualSMCAPI::valueWithFlt(7500)),
                addSensor(1, SMC_MAKE_IDENTIFIER('F','1','A','c'), SmcKeyTypeFloat),
                VirtualSMCAPI::addKey(SMC_MAKE_IDENTIFIER('F','1','M','n'), plugin.data, VirtualSMCAPI::valueWithFlt(0)),
                VirtualSMCAPI::addKey(SMC_MAKE_IDENTIFIER('F','1','M','x'), plugin.data, VirtualSMCAPI::valueWithFlt(7500)),
                VirtualSMCAPI::addKey(SMC_MAKE_IDENTIFIER('F','N','u','m'), plugin.data,
                    VirtualSMCAPI::valueWithUint8(2, nullptr, SMC_KEY_ATTRIBUTE_READ | SMC_KEY_ATTRIBUTE_CONST)),
                // TC0P (CPU proximity): SMCProcessor registers TC0C/TC0c/TC0D-H, never TC0P.
                addSensor(3, SMC_MAKE_IDENTIFIER('T','C','0','P'), SmcKeyTypeSp78),
                addSensor(2, SMC_MAKE_IDENTIFIER('T','G','0','P'), SmcKeyTypeSp78),
            };
            static const char *const names[] {"F0Ac", "F0Mn", "F0Mx", "F1Ac", "F1Mn", "F1Mx", "FNum", "TC0P", "TG0P"};
            for (unsigned i = 0; i < arrsize(keys); ++i)
                if (!keys[i]) acLog("acernitro: SMC key %s not added, skipped\n", names[i]);
        }
        {
            auto ec = reinterpret_cast<const volatile uint8_t *>(mapping->getVirtualAddress());
            bool good = sample();  // optional: out-of-range values are ignored until a valid read
            acLog("acernitro: first EC read%s: fan %02X%02X/%02X%02X ctmp %u gtmp %u ac %u\n", good ? "" : " (out of range, ignored)",
                ec[0x5C], ec[0x5D], ec[0x6A], ec[0x6B], ec[0x58], ec[0x59], ec[0x40] & 1);
        }
        lock = IOLockAlloc();
        acpiLock = IOLockAlloc();
        loop = IOWorkLoop::workLoop();
        timer = IOTimerEventSource::timerEventSource(this, tick);
        hwpTimer = IOTimerEventSource::timerEventSource(this, hwpTick);
        autoTimer = IOTimerEventSource::timerEventSource(this, autoTick);
        if (!lock || !acpiLock || !loop || !timer || !hwpTimer || !autoTimer || loop->addEventSource(timer) != kIOReturnSuccess) {
            acLog("acernitro: start failed: out of memory for locks/work loop\n"); goto failed; }
        if (loop->addEventSource(hwpTimer) != kIOReturnSuccess) { loop->removeEventSource(timer); goto failed; }
        if (loop->addEventSource(autoTimer) != kIOReturnSuccess) { loop->removeEventSource(timer); loop->removeEventSource(hwpTimer); goto failed; }
        attached = true;
        powered = true;
        timer->setTimeoutMS(1000);
        PMinit();
        pmStarted = true;
        provider->joinPMtree(this);
        if (registerPowerDriver(this, states, arrsize(states)) != kIOReturnSuccess)
            acLog("acernitro: registerPowerDriver failed, no sleep/wake hooks\n");
        notifier = VirtualSMCAPI::registerHandler(submit, this);
        if (!notifier) acLog("acernitro: VirtualSMC handler not registered, SMC keys stay unpublished\n");
        {
            if (!checkKernelArgument("-acernitroperfoff") &&
                !__atomic_test_and_set(&perfClaimed, __ATOMIC_ACQUIRE)) {
                for (auto oid : controlOids) { oid->oid_arg1 = this; sysctl_register_oid(oid); }
                for (auto oid : sensorOids) { oid->oid_arg1 = this; sysctl_register_oid(oid); }
                perfRegistered = true;
                IOLockLock(acpiLock);
                autoPerf = !checkKernelArgument("-acernitroautooff");
                gPscale = !checkKernelArgument("-acernitropscaleoff");
                if (autoPerf) autoSchedule(20000, EV_BOOT);
                IOLockUnlock(acpiLock);
            }
            acLog("acernitro: started, ac=%d\n", __atomic_load_n(&ac, __ATOMIC_RELAXED));
            return true;
        }
    failed:
        acLog("acernitro: start failed, see the line above\n");
        shutdown();
        return false;
    }

    IOReturn setPowerState(unsigned long state, IOService *) override {
        IOLockLock(acpiLock);
        if (!state) revertFan("sleep");  // before `powered` drops, so the ACPI call is still allowed
        IOLockLock(lock);
        powered = state != 0;
        if (powered) timer->setTimeoutMS(1000);
        else timer->cancelTimeout();
        IOLockUnlock(lock);
        // A pending sequence (boot or ac) keeps its events in autoWhy and runs again, merged, after the wake.
        if (!state) { slept = true; hwpTimer->cancelTimeout(); autoTimer->cancelTimeout(); autoStep = 0; }
        else if (!slept) {
            acLog("acernitro: power on (initial), not a wake\n");  // PM's first call after registerPowerDriver
        } else {
            slept = false;
            if (hwpOn) hwpTimer->setTimeoutMS(hwpMs);  // resume after wake if it was on
            if (autoPerf) autoSchedule(3000, EV_WAKE);  // wake undoes PL1 55 W: redo mode 1/mode 4 off this thread
        }
        IOLockUnlock(acpiLock);
        return kIOPMAckImplied;
    }

    void systemWillShutdown(IOOptionBits specifier) override {
        if (acpiLock) {
            IOLockLock(acpiLock);
            revertFan("shutdown");
            IOLockUnlock(acpiLock);
        }
        IOService::systemWillShutdown(specifier);
    }

    void stop(IOService *provider) override {
        shutdown();
        IOService::stop(provider);
    }
};

OSDefineMetaClassAndStructors(SMCAcerNitro, IOService)

static int perfHandler SYSCTL_HANDLER_ARGS {
    auto self = static_cast<SMCAcerNitro *>(arg1);
    IOLockLock(self->acpiLock);
    int command = self->lastStatus;
    int error = sysctl_handle_int(oidp, &command, 0, req);
    if (!error && req->newptr) {
        if (command != 1 && command != 2) {
            error = EINVAL;
        } else {
            Reply reply;
            IOReturn rc = kIOReturnNotReady;
            if (self->powered) {
                // Same bytes Linuwu Sense sends: 0x0B = platform profile, then 0x01 balanced / 0x04 performance.
                if (command == 2) {
                    // Force a real mode change so the SMM handler cannot skip an unchanged mode.
                    Reply first;
                    rc = wmid("WMBH", 0x16, 0x010B, first, false);
                    SYSLOG("acernitro", "WMBH 0x16 balanced rc=0x%x", rc);
                    IOSleep(500);
                }
                rc = wmid("WMBH", 0x16, 0x040B, reply, false);
            }
            uint64_t value = 0;
            if (rc == kIOReturnSuccess) {
                if (reply.len)
                    value = reply.b[0];
                else if (reply.isInt)
                    value = reply.num;
                else
                    error = EPROTO;
            } else {
                error = EIO;
            }
            self->lastStatus = error ? (rc ? rc : kIOReturnBadMessageID) : static_cast<int>(value);
            SYSLOG("acernitro", "perf=%d WMBH 0x16 performance rc=0x%x reply=%s value=0x%llx", command, rc,
                error ? "unavailable" : (reply.isInt ? "integer" : "byte0"), value);
        }
    }
    IOLockUnlock(self->acpiLock);
    return error;
}

static int ctlHandler SYSCTL_HANDLER_ARGS {
    auto self = static_cast<SMCAcerNitro *>(arg1);
    IOLockLock(self->acpiLock);
    int value = req->oldptr ? self->ctlRead(arg2) : 0;  // skip the firmware query on a plain write
    int error = sysctl_handle_int(oidp, &value, 0, req);
    if (!error && req->newptr) error = self->ctlWrite(arg2, value);
    IOLockUnlock(self->acpiLock);
    return error;
}

static int sensorHandler SYSCTL_HANDLER_ARGS {
    auto self = static_cast<SMCAcerNitro *>(arg1);
    int value = arg2 == 4 ? __atomic_load_n(&self->ac, __ATOMIC_RELAXED) : self->values[arg2]->get();
    return sysctl_handle_int(oidp, &value, 0, req);
}

static constexpr int limitWatts(uint32_t limit, uint32_t units) {
    return (limit & 0x8000) ? static_cast<int>((limit & 0x7FFF) >> (units & 15)) : -1;
}
static_assert(limitWatts(0x180C8, 3) == 25 && limitWatts(0x81B8, 3) == 55 &&
              limitWatts(0x00C8, 3) == -1, "RAPL power, enable and unit fields");

// Reads MCHBAR+0x5938 (units) and +0x59A0/0x59A4 (package limit, 64 bits). Read-only mapping.
static bool mmioRegs(uint32_t *unitsOut, uint64_t *limitOut) {
    auto iter = IORegistryIterator::iterateOver(gIOServicePlane, kIORegistryIterateRecursively);
    if (!iter) return false;
    bool ok = false;
    while (auto entry = iter->getNextObject()) {
        auto pci = OSDynamicCast(IOPCIDevice, entry);
        if (!pci || pci->getBusNumber() != 0) continue;
        // Address 00:00.0 explicitly, even when MC has no published IOPCIDevice.
        IOPCIAddressSpace host {};
        if (pci->configRead32(host, 0) != 0xA7168086) continue;
        uint32_t low = pci->configRead32(host, 0x48);
        uint32_t high = pci->configRead32(host, 0x4C);
        // MHBR starts at bit 15 in this BIOS. The i5-13420H has 39 physical address bits.
        constexpr uint64_t addressMask = ((1ULL << 39) - 1) & ~0x7FFFULL;
        uint64_t bar = (static_cast<uint64_t>(high) << 32) | low;
        uint64_t base = bar & addressMask;
        if (!base || (bar & ~addressMask) != 1) break;
        auto desc = IOMemoryDescriptor::withPhysicalAddress(base + 0x5000ULL, 0x1000, kIODirectionIn);
        if (!desc) break;
        auto map = desc->map(kIOMapReadOnly | kIOMapInhibitCache);
        desc->release();
        if (!map) break;
        auto regs = reinterpret_cast<const volatile uint32_t *>(map->getVirtualAddress());
        uint32_t units = regs[0x938 / 4], lo = regs[0x9A0 / 4], hi = regs[0x9A4 / 4];
        if (units != UINT32_MAX && lo != UINT32_MAX && hi != UINT32_MAX) {
            *unitsOut = units;
            *limitOut = (static_cast<uint64_t>(hi) << 32) | lo;
            ok = true;
        }
        map->release();
        break;
    }
    iter->release();
    return ok;
}

static int mmioLimit(bool shortTerm) {
    uint32_t units;
    uint64_t limit;
    if (!mmioRegs(&units, &limit)) return -1;
    return limitWatts(static_cast<uint32_t>(shortTerm ? limit >> 32 : limit), units);
}

// RAPL PL1 time window: 2^Y * (1 + Z/4) time units, Y = bits 21:17, Z = bits 23:22, unit = 1/2^(units 19:16) s.
static constexpr int tauMs(uint32_t limit, uint32_t units) {
    return static_cast<int>(((1ULL << ((limit >> 17) & 31)) * (4 + ((limit >> 22) & 3)) * 1000ULL / 4) >> ((units >> 16) & 15));
}
static_assert(tauMs(0x00DD8000, 0x000A0E03) == 28000, "PL1 tau: Y=14 Z=2 at 1/1024 s ~ 28 s");

static constexpr int batteryState(uint8_t flags, uint8_t charge) {
    if (!(flags & 1) || (flags & 8)) return 0;  // MBTS absent or MFCF full
    if (charge & 0x20) return 2;                // MBPC takes precedence over MBDX in _BST
    return (flags >> 6) & 1;
}
static_assert(batteryState(0x41, 0x20) == 2 && batteryState(0x41, 0) == 1 &&
              batteryState(0x49, 0x20) == 0 && batteryState(0, 0x20) == 0, "BAT1._BST priority");

static int64_t msrLimit(int id) {
    uint32_t low, high, units, unused;
    uint32_t msr = 0x610;
    switch (id) {
    case CORE_REASONS: case GFX_REASONS: case RING_REASONS:
        if (rdmsr_carefully(id, &low, &high)) return -1;
        return (static_cast<uint64_t>(high) << 32) | low;
    case PERF_STATUS: case PERF_LOG:
        if (rdmsr_carefully(CORE_REASONS, &low, &high)) return -1;
        return id == PERF_STATUS ? low & 0xFFFF : low >> 16;
    case PSYS_PL1: case PSYS_PL2: case PSYS_PL1_ENABLE: case PSYS_PL2_ENABLE:
        msr = 0x65C;
        break;
    case PL4:
        msr = 0x601;
        break;
    }

    if (rdmsr_carefully(msr, &low, &high)) return -1;
    switch (id) {
    case PKG_LOCK: return high >> 31;
    case PKG_PL1_ENABLE: case PSYS_PL1_ENABLE: return (low >> 15) & 1;
    case PKG_PL2_ENABLE: case PSYS_PL2_ENABLE: return (high >> 15) & 1;
    }
    if (rdmsr_carefully(0x606, &units, &unused)) return -1;
    switch (id) {
    case PL1_MSR: return limitWatts(low, units);
    case PL2_MSR: return limitWatts(high, units);
    case PSYS_PL1: return (low & 0x7FFF) >> (units & 15);
    case PSYS_PL2: return (high & 0x7FFF) >> (units & 15);
    case PL4: return (low & 0x1FFF) >> (units & 15);
    default: return -1;
    }
}

static int limitHandler SYSCTL_HANDLER_ARGS {
    auto self = static_cast<SMCAcerNitro *>(arg1);
    int64_t value = -1;
    IOLockLock(self->acpiLock);
    if (self->powered) {
        auto ec = reinterpret_cast<const volatile uint8_t *>(self->mapping->getVirtualAddress());
        switch (arg2) {
        case IDPF: value = self->embxByte(0xD2); break;
        case CAUM: value = self->embxByte(0xD1); break;
        case ACTP_RAW: value = ec[0x6D]; break;
        case BTST_BIT: value = (ec[0x48] >> 5) & 1; break;
        case BATTERY_STATE: value = batteryState(ec[0x71], ec[0x72]); break;
        case PL1_MMIO: case PL2_MMIO: value = mmioLimit(arg2 == PL2_MMIO); break;
        default: value = msrLimit(arg2); break;
        }
    }
    IOLockUnlock(self->acpiLock);
    if ((oidp->oid_kind & CTLTYPE) == CTLTYPE_QUAD)
        return SYSCTL_OUT(req, &value, sizeof(value));
    int scalar = static_cast<int>(value);
    return sysctl_handle_int(oidp, &scalar, 0, req);
}

// Caller holds acpiLock. Evaluates IETM.GDDV once and logs IDPF/CAUM/PL1 around it. Returns an errno.
static int gddvLocked(SMCAcerNitro *self) {
    int error;
    if (!self->powered || !self->embx) {
        acLog("acernitro: GDDV unavailable: powered=%d EMBX=%d\n", self->powered, self->embx != nullptr);
        return EIO;
    }

    auto plane = IORegistryEntry::getPlane("IOACPIPlane");
    auto iter = plane ? IORegistryIterator::iterateOver(plane, kIORegistryIterateRecursively) : nullptr;
    error = ENOENT;
    if (iter) {
        while (auto entry = iter->getNextObject()) {
            auto dev = OSDynamicCast(IOACPIPlatformDevice, entry);
            if (!dev || strcmp(entry->getName(plane), "IETM") || !acpiStringEquals(dev, "_UID", "IETM") ||
                !(acpiStringEquals(dev, "_HID", "INTC10A0") || acpiStringEquals(dev, "_HID", "INTC1041")))
                continue;
            acLog("acernitro: GDDV before idpf=%d caum=%d pl1_mmio=%d W\n",
                self->embxByte(0xD2), self->embxByte(0xD1), mmioLimit(false));
            OSObject *result = nullptr;
            auto rc = dev->evaluateObject("GDDV", &result);
            auto package = OSDynamicCast(OSArray, result);
            acLog("acernitro: GDDV after idpf=%d caum=%d pl1_mmio=%d W rc=0x%x type=%s count=%d\n",
                self->embxByte(0xD2), self->embxByte(0xD1), mmioLimit(false), rc,
                result ? result->getMetaClass()->getClassName() : "null",
                package ? static_cast<int>(package->getCount()) : -1);
            error = rc != kIOReturnSuccess ? EIO : (package && package->getCount() == 1 ? 0 : EPROTO);
            OSSafeReleaseNULL(result);
            break;
        }
        iter->release();
    }
    if (error == ENOENT) acLog("acernitro: GDDV not evaluated: IETM not found in IOACPIPlane\n");
        return error;
}

static int gddvHandler SYSCTL_HANDLER_ARGS {
    int command = 0;
    int error = sysctl_handle_int(oidp, &command, 0, req);
    if (error || !req->newptr) return error;
    if (checkKernelArgument("-acernitrogddvoff")) return EPERM;
    if (command != 1) return EINVAL;

    auto self = static_cast<SMCAcerNitro *>(arg1);
    IOLockLock(self->acpiLock);
    error = gddvLocked(self);
    IOLockUnlock(self->acpiLock);
    return error;
}

// Per-CPU, read-only. Exported by com.apple.kpi.unsupported (the same KPIs CpuTscSync uses); the SDK has no header.
extern "C" void mp_rendezvous_no_intrs(void (*action)(void *), void *arg);
extern "C" int cpu_number(void);

namespace {
constexpr int kMaxCpus = 64;
// MSRs read on every logical CPU. -1 in the output = the MSR faulted (not present).
constexpr uint32_t kCpuMsrs[] {0x770, 0x771, 0x774, 0x772, 0x1B0, 0x198, 0x199, 0xE7, 0xE8, 0x773, 0x777, 0x19C, 0x19B};
enum { M_PM_ENABLE, M_HWP_CAP, M_HWP_REQ, M_HWP_REQ_PKG, M_EPB, M_PERF_STATUS, M_PERF_CTL, M_MPERF, M_APERF, M_HWP_INT, M_HWP_STATUS, M_THERM_STATUS, M_THERM_INT, M_COUNT };
struct CpuSample {
    bool seen;
    uint32_t coreType;  // CPUID.1A EAX[31:24]: 0x40 P-core, 0x20 E-core
    bool ok[M_COUNT];
    uint64_t v[M_COUNT];
};

void sampleCpu(void *arg) {
    int cpu = cpu_number();
    if (cpu < 0 || cpu >= kMaxCpus) return;
    auto &s = static_cast<CpuSample *>(arg)[cpu];
    uint32_t a = 0x1A, b, c = 0, d;
    asm volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    s.coreType = a >> 24;
    for (int i = 0; i < M_COUNT; ++i) {
        uint32_t lo, hi;
        s.ok[i] = !rdmsr_carefully(kCpuMsrs[i], &lo, &hi);
        s.v[i] = s.ok[i] ? (static_cast<uint64_t>(hi) << 32) | lo : 0;
    }
    s.seen = true;
}

int64_t msr64(uint32_t msr) {
    uint32_t lo, hi;
    return rdmsr_carefully(msr, &lo, &hi) ? -1 : static_cast<int64_t>((static_cast<uint64_t>(hi) << 32) | lo);
}
}  // namespace

static int cpuMsrHandler SYSCTL_HANDLER_ARGS {
    if (req->newptr) return EPERM;
    constexpr size_t kSamples = sizeof(CpuSample) * kMaxCpus, kText = 8192;
    auto first = static_cast<CpuSample *>(IOMallocZero(kSamples));
    auto second = static_cast<CpuSample *>(IOMallocZero(kSamples));
    auto text = static_cast<char *>(IOMallocZero(kText));
    int error = ENOMEM;
    if (first && second && text) {
        int64_t e0 = msr64(0x611);
        mp_rendezvous_no_intrs(sampleCpu, first);
        IOSleep(20);  // APERF/MPERF and package energy window
        mp_rendezvous_no_intrs(sampleCpu, second);
        int64_t e1 = msr64(0x611), units = msr64(0x606);
        // Package power over the window: energy unit = 1/2^ESU J (0x606 bits 12:8); 32-bit counter wraps.
        long long pkgMw = e0 >= 0 && e1 >= 0 && units >= 0
            ? (long long)((((uint32_t)e1 - (uint32_t)e0) * 1000ULL >> ((units >> 8) & 0x1F)) * 1000 / 20) : -1;

        int64_t info = msr64(0xCE), turbo = msr64(0x1AD), misc = msr64(0x1A0);
        unsigned baseMHz = info >= 0 ? ((info >> 8) & 0xFF) * 100 : 0;
        size_t n = snprintf(text, kText,
            "base_mhz=%u turbo_ratio_limit=0x%llx turbo_disabled=%lld pkg_therm_status=0x%llx pkg_therm_int=0x%llx pkg_mw=%lld\n"
            "cpu type pm_en hwp_cap(hi/guar/eff/lo) hwp_req(min/max/des/epp) hwp_req_pkg epb perf_status perf_ctl eff_mhz hwp_int hwp_status therm_status therm_int\n",
            baseMHz, turbo, misc >= 0 ? (misc >> 38) & 1 : -1LL, msr64(0x1B1), msr64(0x1B2), pkgMw);
        for (int cpu = 0; cpu < kMaxCpus && n < kText; ++cpu) {
            auto &a = first[cpu], &b = second[cpu];
            if (!a.seen || !b.seen) continue;
            auto field = [&](int i) { return b.ok[i] ? static_cast<long long>(b.v[i]) : -1LL; };
            uint64_t cap = b.v[M_HWP_CAP], req = b.v[M_HWP_REQ];
            uint64_t dm = b.v[M_MPERF] - a.v[M_MPERF], da = b.v[M_APERF] - a.v[M_APERF];
            long long mhz = b.ok[M_MPERF] && b.ok[M_APERF] && dm ? static_cast<long long>(baseMHz * da / dm) : -1;
            n += snprintf(text + n, kText - n,
                "%d %s %lld %lld/%lld/%lld/%lld %lld/%lld/%lld/%lld 0x%llx %lld %lld %lld %lld 0x%llx 0x%llx 0x%llx 0x%llx\n",
                cpu, a.coreType == 0x40 ? "P" : a.coreType == 0x20 ? "E" : "?",
                field(M_PM_ENABLE) >= 0 ? field(M_PM_ENABLE) & 1 : -1LL,
                b.ok[M_HWP_CAP] ? (long long)(cap & 0xFF) : -1LL, b.ok[M_HWP_CAP] ? (long long)((cap >> 8) & 0xFF) : -1LL,
                b.ok[M_HWP_CAP] ? (long long)((cap >> 16) & 0xFF) : -1LL, b.ok[M_HWP_CAP] ? (long long)((cap >> 24) & 0xFF) : -1LL,
                b.ok[M_HWP_REQ] ? (long long)(req & 0xFF) : -1LL, b.ok[M_HWP_REQ] ? (long long)((req >> 8) & 0xFF) : -1LL,
                b.ok[M_HWP_REQ] ? (long long)((req >> 16) & 0xFF) : -1LL, b.ok[M_HWP_REQ] ? (long long)((req >> 24) & 0xFF) : -1LL,
                field(M_HWP_REQ_PKG), field(M_EPB) >= 0 ? field(M_EPB) & 0xF : -1LL,
                field(M_PERF_STATUS) >= 0 ? (field(M_PERF_STATUS) >> 8) & 0xFF : -1LL,
                field(M_PERF_CTL) >= 0 ? (field(M_PERF_CTL) >> 8) & 0xFF : -1LL, mhz, field(M_HWP_INT), field(M_HWP_STATUS), field(M_THERM_STATUS), field(M_THERM_INT));
        }
        if (n >= kText) n = kText - 1;
        error = SYSCTL_OUT(req, text, n + 1);
    }
    if (first) IOFree(first, kSamples);
    if (second) IOFree(second, kSamples);
    if (text) IOFree(text, kText);
    return error;
}

// Same message SMCBatteryManager sends on a real AC change (VirtualSMC BatteryManager.cpp:104-107):
// IOPMrootDomain::receivePowerNotification(kIOPMSetACAdaptorConnected | kIOPMSetValue * connected).
// Writes no hardware: only the kernel's power-source state. SMCBatteryManager's own poll re-sends "connected".
static int acPulseHandler SYSCTL_HANDLER_ARGS {
    int command = 0;
    int error = sysctl_handle_int(oidp, &command, 0, req);
    if (error || !req->newptr) return error;
    if (checkKernelArgument("-acernitroacoff")) return EPERM;
    if (command != 1) return EINVAL;
    auto self = static_cast<SMCAcerNitro *>(arg1);
    if (!__atomic_load_n(&self->ac, __ATOMIC_RELAXED)) return ENXIO;  // EC says no adapter: refuse
    auto root = IOService::getPMRootDomain();
    if (!root) return ENOENT;
    constexpr uint32_t kSetValue = 1 << 16, kSetACAdaptorConnected = 1 << 18;
    IOLockLock(self->acpiLock);
    acLog("acernitro: acpulse: adapter disconnected (simulated)\n");
    root->receivePowerNotification(kSetACAdaptorConnected);
    IOSleep(2000);
    root->receivePowerNotification(kSetACAdaptorConnected | kSetValue);
    acLog("acernitro: acpulse: adapter connected\n");
    IOLockUnlock(self->acpiLock);
    return 0;
}

// Hex dump of the read-only EC mapping the sensors already use (0xFE708500, 256 bytes), 16 bytes per line.
static int ecDumpHandler SYSCTL_HANDLER_ARGS {
    if (req->newptr) return EPERM;
    auto self = static_cast<SMCAcerNitro *>(arg1);
    char text[16 * (6 + 16 * 3) + 1] {};
    size_t n = 0;
    IOLockLock(self->lock);
    if (!self->mapping) { IOLockUnlock(self->lock); return EIO; }
    auto bytes = reinterpret_cast<const volatile uint8_t *>(self->mapping->getVirtualAddress());
    for (unsigned row = 0; row < 16; ++row) {
        n += snprintf(text + n, sizeof(text) - n, "%02X:", row * 16);
        for (unsigned col = 0; col < 16; ++col) n += snprintf(text + n, sizeof(text) - n, " %02X", bytes[row * 16 + col]);
        n += snprintf(text + n, sizeof(text) - n, "\n");
    }
    IOLockUnlock(self->lock);
    return SYSCTL_OUT(req, text, n + 1);
}


// User-approved: the only MSR this kext writes is IA32_HWP_REQUEST (0x774), and only here.
// Boost keeps min (7:0), max (15:8) and every bit above 31, and sets desired (23:16) = 0 (the core picks its clock)
// and EPP (31:24) = 0, only on cores where either field is not already 0. The value before the first boost is
// saved per core; restore writes it back. A core is skipped unless HWP is on (IA32_PM_ENABLE bit 0) and 0x774 reads.
namespace {
uint64_t hwpSaved[kMaxCpus];
bool hwpSavedValid[kMaxCpus];
struct HwpOp { int command; uint64_t *count; int touched; bool pscale; };

void hwpApply(void *arg) {
    auto op = static_cast<HwpOp *>(arg);
    int cpu = cpu_number();
    if (cpu < 0 || cpu >= kMaxCpus) return;
    uint32_t lo, hi;
    if (rdmsr_carefully(0x770, &lo, &hi) || !(lo & 1)) return;
    if (rdmsr_carefully(0x774, &lo, &hi)) return;
    uint64_t old = (static_cast<uint64_t>(hi) << 32) | lo, value;
    if (op->command == 1) {
        if (!hwpSavedValid[cpu]) { hwpSaved[cpu] = old; hwpSavedValid[cpu] = true; }
        value = old & ~0xFFFF0000ULL;
        // P-cores (CPUID.1A type 0x40) count ~78.7 MHz per HWP unit; XCPM writes max 46 thinking 100 MHz (~3.6 GHz).
        // Raise max (15:8) to 58 (~4.6 GHz), never above the core's highest performance (0x771 bits 7:0).
        if (op->pscale) {
            uint32_t a = 0x1A, b, c = 0, d;
            asm volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
            uint32_t capLo, capHi;
            if ((a >> 24) == 0x40 && !rdmsr_carefully(0x771, &capLo, &capHi)) {
                uint64_t target = capLo & 0xFF;
                if (target > 58) target = 58;
                if (((value >> 8) & 0xFF) < target) value = (value & ~0xFF00ULL) | (target << 8);
            }
        }
        if (value == old) { __atomic_fetch_add(&op->touched, 1, __ATOMIC_RELAXED); return; }
        if (op->count) __atomic_fetch_add(op->count, 1, __ATOMIC_RELAXED);
    } else {
        if (!hwpSavedValid[cpu]) return;
        value = hwpSaved[cpu];
        hwpSavedValid[cpu] = false;
    }
    wrmsr64(0x774, value);
    __atomic_fetch_add(&op->touched, 1, __ATOMIC_RELAXED);
}
}  // namespace

// Caller holds acpiLock. Returns true if at least one core has HWP on.
static bool hwpRun(int command, uint64_t *count) {
    HwpOp op {command, count, 0, gPscale};
    mp_rendezvous_no_intrs(hwpApply, &op);
    return op.touched > 0;
}

static int hwpBoostHandler SYSCTL_HANDLER_ARGS {
    auto self = static_cast<SMCAcerNitro *>(arg1);
    IOLockLock(self->acpiLock);
    int command = self->hwpOn;
    int error = sysctl_handle_int(oidp, &command, 0, req);
    if (!error && req->newptr) {
        if (checkKernelArgument("-acernitrohwpoff")) error = EPERM;
        else if (command != 0 && command != 1) error = EINVAL;
        else if (command == 1 && !self->hwpOn) {
            if (!self->powered || !hwpRun(1, nullptr)) error = ENXIO;
            else { self->hwpOn = true; self->hwpTimer->setTimeoutMS(self->hwpMs); }
            acLog("acernitro: hwpboost on, every %u ms: %d\n", self->hwpMs, error);
        } else if (command == 0 && self->hwpOn) {
            self->hwpOn = false;
            self->hwpTimer->cancelTimeout();
            hwpRun(0, nullptr);
            acLog("acernitro: hwpboost off, restored; re-applied %llu times\n", self->hwpCount);
        }
    }
    IOLockUnlock(self->acpiLock);
    return error;
}

static int hwpMsHandler SYSCTL_HANDLER_ARGS {
    auto self = static_cast<SMCAcerNitro *>(arg1);
    IOLockLock(self->acpiLock);
    int ms = static_cast<int>(self->hwpMs);
    int error = sysctl_handle_int(oidp, &ms, 0, req);
    if (!error && req->newptr) {
        if (ms < 250 || ms > 10000) error = EINVAL;
        else {
            self->hwpMs = static_cast<uint32_t>(ms);
            if (self->hwpOn) self->hwpTimer->setTimeoutMS(self->hwpMs);
        }
    }
    IOLockUnlock(self->acpiLock);
    return error;
}

static int hwpCountHandler SYSCTL_HANDLER_ARGS {
    if (req->newptr) return EPERM;
    auto self = static_cast<SMCAcerNitro *>(arg1);
    uint64_t count = __atomic_load_n(&self->hwpCount, __ATOMIC_RELAXED);
    return SYSCTL_OUT(req, &count, sizeof(count));
}

static int autoPerfHandler SYSCTL_HANDLER_ARGS {
    auto self = static_cast<SMCAcerNitro *>(arg1);
    IOLockLock(self->acpiLock);
    int value = self->autoPerf;
    int error = sysctl_handle_int(oidp, &value, 0, req);
    if (!error && req->newptr) {
        if (checkKernelArgument("-acernitroautooff")) error = EPERM;
        else if (value != 0 && value != 1) error = EINVAL;
        else {
            self->autoPerf = value;
            if (!value) { self->autoTimer->cancelTimeout(); self->autoStep = 0; self->autoWhy = 0; }  // hwpboost stays as it is
        }
    }
    IOLockUnlock(self->acpiLock);
    return error;
}

static int logHandler SYSCTL_HANDLER_ARGS {
    if (req->newptr) return EPERM;
    auto text = static_cast<char *>(IOMalloc(kLogLines * kLogWidth + 1));
    if (!text) return ENOMEM;
    size_t n = 0;
    IOSimpleLockLock(gLogLock);
    for (unsigned i = 0; i < kLogLines; ++i) {
        const char *line = gLog[(gLogNext + i) % kLogLines];
        if (!line[0]) continue;
        size_t len = strnlen(line, kLogWidth - 1);
        memcpy(text + n, line, len);
        n += len;
        if (len && line[len - 1] != '\n') text[n++] = '\n';
    }
    IOSimpleLockUnlock(gLogLock);
    text[n] = 0;
    int error = SYSCTL_OUT(req, text, n + 1);
    IOFree(text, kLogLines * kLogWidth + 1);
    return error;
}

static int tauHandler SYSCTL_HANDLER_ARGS {
    auto self = static_cast<SMCAcerNitro *>(arg1);
    int64_t value = -1;
    uint32_t units = 0, low, high, unused;
    uint64_t limit = 0;
    IOLockLock(self->acpiLock);
    if (arg2 == 0 || arg2 == 2) {
        if (!rdmsr_carefully(0x610, &low, &high) && !rdmsr_carefully(0x606, &units, &unused)) {
            limit = (static_cast<uint64_t>(high) << 32) | low;
            value = arg2 == 2 ? static_cast<int64_t>(limit) : tauMs(low, units);
        }
    } else if (mmioRegs(&units, &limit)) {
        value = arg2 == 3 ? static_cast<int64_t>(limit) : tauMs(static_cast<uint32_t>(limit), units);
    }
    IOLockUnlock(self->acpiLock);
    if ((oidp->oid_kind & CTLTYPE) == CTLTYPE_QUAD) return SYSCTL_OUT(req, &value, sizeof(value));
    int scalar = static_cast<int>(value);
    return sysctl_handle_int(oidp, &scalar, 0, req);
}

static int pscaleHandler SYSCTL_HANDLER_ARGS {
    auto self = static_cast<SMCAcerNitro *>(arg1);
    IOLockLock(self->acpiLock);
    int value = gPscale;
    int error = sysctl_handle_int(oidp, &value, 0, req);
    if (!error && req->newptr) {
        if (checkKernelArgument("-acernitropscaleoff")) error = EPERM;
        else if (value != 0 && value != 1) error = EINVAL;
        else gPscale = value;  // takes effect on the next hwpboost tick; 0 leaves max to XCPM's next write
    }
    IOLockUnlock(self->acpiLock);
    return error;
}

static int fanTimeoutHandler SYSCTL_HANDLER_ARGS {
    int value = __atomic_load_n(&gFanTimeout, __ATOMIC_RELAXED);
    int error = sysctl_handle_int(oidp, &value, 0, req);
    if (error || !req->newptr) return error;
    if (value < 10 || value > 300) return EINVAL;
    __atomic_store_n(&gFanTimeout, value, __ATOMIC_RELAXED);
    return 0;
}

// Package power over a 50 ms window: MSR 0x611 (32-bit, wraps), energy unit 1/2^ESU J (0x606 bits 12:8).
// The size probe (no oldptr) skips the measurement, so `sysctl` waits one window, not two.
static int pkgPowerHandler SYSCTL_HANDLER_ARGS {
    if (req->newptr) return EPERM;
    int mw = -1;
    if (req->oldptr) {
        int64_t e0 = msr64(0x611);
        IOSleep(50);
        int64_t e1 = msr64(0x611), units = msr64(0x606);
        if (e0 >= 0 && e1 >= 0 && units >= 0)
            mw = static_cast<int>((((uint32_t)e1 - (uint32_t)e0) * 1000000ULL >> ((units >> 8) & 0x1F)) / 50);
    }
    return sysctl_handle_int(oidp, &mw, 0, req);
}

// SPDX-License-Identifier: BSD-3-Clause
#include <Headers/kern_api.hpp>
#include <Headers/plugin_start.hpp>

static const char *disabled[] {"-acernitrooff", "-liludisable", "-vsmcoff"};
static const char *debug[] {"-acernitrodbg", "-vsmcdbg"};

PluginConfiguration ADDPR(config) {
    xStringify(PRODUCT_NAME), parseModuleVersion(xStringify(MODULE_VERSION)),
    LiluAPI::AllowNormal, disabled, arrsize(disabled), debug, arrsize(debug),
    nullptr, 0, KernelVersion::Sequoia, KernelVersion::Sequoia, []() {}
};

extern bool ADDPR(startSuccess);

// Results of the Lilu handshake, logged later by SMCAcerNitro::start (the log ring is not up yet here).
// -1 = step not reached. Values are LiluAPI::Error.
int gLiluAccess = -1, gLiluShouldLoad = -1;
uint64_t gLiluStartNs = 0;

// Same as Lilu's Library/plugin_start.cpp kern_start, with one change: requestAccess(…, false) waits for
// Lilu's lock instead of IOLockTryLock, so a plugin that loads while another one holds the lock no longer
// fails with LockError for the whole boot.
EXPORT extern "C" kern_return_t ADDPR(kern_start)(kmod_info_t *, void *) {
    ADDPR(startSuccess) = false;  // plugin_start.cpp defaults it to true under LILU_CUSTOM_KMOD_INIT
    uint64_t abs;
    clock_get_uptime(&abs);
    absolutetime_to_nanoseconds(abs, &gLiluStartNs);
    lilu_get_boot_args("liludelay", &ADDPR(debugPrintDelay), sizeof(ADDPR(debugPrintDelay)));

    auto error = lilu.requestAccess(parseModuleVersion(xStringify(MODULE_VERSION)), false);
    gLiluAccess = static_cast<int>(error);
    if (error == LiluAPI::Error::NoError) {
        error = lilu.shouldLoad(ADDPR(config).product, ADDPR(config).version, ADDPR(config).runmode,
                                ADDPR(config).disableArg, ADDPR(config).disableArgNum, ADDPR(config).debugArg,
                                ADDPR(config).debugArgNum, ADDPR(config).betaArg, ADDPR(config).betaArgNum,
                                ADDPR(config).minKernel, ADDPR(config).maxKernel, ADDPR(debugEnabled));
        gLiluShouldLoad = static_cast<int>(error);
        if (error == LiluAPI::Error::NoError) {
            ADDPR(startSuccess) = true;
            ADDPR(config).pluginStart();
        }
        lilu.releaseAccess();
    }
    for (size_t i = 0; i < ADDPR(config).debugArgNum; i++)
        if (checkKernelArgument(ADDPR(config).debugArg[i])) { ADDPR(debugEnabled) = true; break; }
    if (checkKernelArgument("-liludbgall")) ADDPR(debugEnabled) = true;
    return KERN_SUCCESS;
}

EXPORT extern "C" kern_return_t ADDPR(kern_stop)(kmod_info_t *, void *) {
    return ADDPR(startSuccess) ? KERN_FAILURE : KERN_SUCCESS;
}

// The kext needs nothing from Lilu after load (pluginStart is empty, no patches); only shouldLoad's gates
// matter. When the handshake never reached shouldLoad (Lilu already closed requests: TooLate, or offline),
// apply the same gates here so a late load still comes up.
bool acernitroOwnGates() {
    for (auto arg : disabled) if (checkKernelArgument(arg)) return false;
    return getKernelVersion() == KernelVersion::Sequoia;
}

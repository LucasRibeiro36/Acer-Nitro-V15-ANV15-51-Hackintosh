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

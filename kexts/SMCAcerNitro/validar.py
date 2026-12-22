"""Verificação estática local. Executar com python3 -I validar.py."""
from pathlib import Path
import plistlib
import re

root = Path(__file__).resolve().parent
src = (root / 'SMCAcerNitro.cpp').read_text()
info = plistlib.loads((root / 'Info.plist').read_bytes())
name = info['CFBundleExecutable']
personality = info['IOKitPersonalities'][name]
assert personality['IOProviderClass'] == 'IOACPIPlatformDevice'
assert personality['IONameMatch'] == 'PNP0C09'
assert personality['IOClass'] == name
assert {'as.vit9696.Lilu', 'as.vit9696.VirtualSMC'} <= info['OSBundleLibraries'].keys()
keys = [''.join(re.findall("'(.)'", args))
        for args in re.findall(r'SMC_MAKE_IDENTIFIER\(([^)]+)\)', src)]
assert keys == ['F0Ac', 'F0Mn', 'F0Mx', 'F1Ac', 'F1Mn', 'F1Mx', 'FNum', 'TC0P', 'TG0P'] == sorted(keys)
assert src.count('valueWithFlt(7500)') == 2
assert 'com.apple.iokit.IOPCIFamily' in info['OSBundleLibraries']
for macro, names, kind in (
    ('ACER_LIMIT', 'pl1_msr pl2_msr pl1_mmio pl2_mmio perf_limit_status perf_limit_log '
     'psys_pl1 psys_pl2 psys_pl1_enable psys_pl2_enable pl4 pl1_msr_enable pl2_msr_enable '
     'pkg_msr_lock actp_raw btst battery_state idpf caum', 'INT'),
    ('ACER_REASON', 'perf_limit_reasons gfx_perf_limit_reasons ring_perf_limit_reasons', 'QUAD'),
):
    definition = src.split('#define ' + macro + '(', 1)[1].split('\n', 3)
    assert 'CTLTYPE_' + kind + ' | CTLFLAG_RD | CTLFLAG_LOCKED' in definition[1]
    for oid in names.split():
        assert f'{macro}({oid},' in src
        assert len(re.findall(r'&sysctl__kern_acernitro_' + oid + r'\b', src)) == 1
assert 'map(kIOMapReadOnly | kIOMapInhibitCache)' in src
assert 'const volatile uint8_t *' in src
assert '0xFE708500ULL, 256, kIODirectionIn' in src
assert '0xFE708A00ULL, 256, kIODirectionIn' in src
assert 'embx = descriptor->map(kIOMapReadOnly | kIOMapInhibitCache)' in src
assert src.count('evaluateObject("GDDV", &result)') == 1
handler = src.split('static int gddvLocked(SMCAcerNitro *self) {')[1]
assert 'evaluateObject("GDDV", &result)' in handler
assert all(check in handler for check in ('!req->newptr', 'command != 1', '"-acernitrogddvoff"',
                                         'IOLockLock(self->acpiLock)', 'OSSafeReleaseNULL(result)'))
assert '&sysctl__kern_acernitro_gddv' in src
project = plistlib.loads((root / f'{name}.xcodeproj/project.pbxproj').read_bytes())
objects = project['objects']
target, = objects[project['rootObject']]['targets']
phase, = objects[target]['buildPhases']
paths = {objects[objects[f]['fileRef']]['path'] for f in objects[phase]['files']}
assert paths == {'SMCAcerNitro.cpp', 'kern_start.cpp',
                 'Lilu.kext/Contents/Resources/Library/plugin_start.cpp'}
print('OK: plist, matching, dependências, keys, mapa e fontes do target')
# The node must be registered exactly once (logEarly); a second insert makes a cycle in the sysctl list and hangs boot.
assert src.count('sysctl_register_oid(&sysctl__kern_acernitro);') == 1, 'kern.acernitro node registered more than once'

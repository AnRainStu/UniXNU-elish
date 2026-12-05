#!/usr/bin/env bash
set -euo pipefail

out=$(cd -- "$(dirname -- "$0")" && pwd)
device=${ELISH_PROBE_DEVICE:-"$out/device"}
result="$out"
probe=15
reset=${ELISH_ROOT_RESET_SECONDS:-45}
extra_args=()
data_args=()
if [[ ${1:-} == --firmware-list ]]; then
    result="$out/run-firmware-list-usb"
    probe=16
    extra_args=(--kernel-arg native-ufs-probe=16)
    mkdir -- "$result"
elif [[ ${1:-} == --output ]]; then
    result=${2:?expected the output directory}
    if [[ ${3:-} == --root-check ]]; then
        probe=10
        extra_args=(--kernel-arg native-ufs-probe=10 --kernel-arg native-ufs-diagnostics=1 --kernel-arg native-ufs-root-reset=45)
    elif [[ ${3:-} == --root-media ]]; then
        : "${ELISH_ROOT_UFS_ARCHIVE:?expected the ABI-checked, verified-root archive}"
        probe=0
        extra_args=(--kernel-arg native-ufs-probe=0 --kernel-arg native-ufs-root=1 --kernel-arg pmgr=2
                    --kernel-arg native-ufs-diagnostics=1 --kernel-arg native-ufs-root-reset=$reset --kernel-arg offline-apfs-load=1)
    fi
    mkdir -- "$result"
    result=$(realpath -- "$result")
fi
if [[ -n ${ELISH_OWNER_DATA_SEED:-} ]]; then
    data_args=(--data-ramdisk "$ELISH_OWNER_DATA_SEED")
fi
if [[ ${ELISH_PANIC_ON_CRASH_DISABLED:-0} == 1 ]]; then
    extra_args+=(--kernel-arg panic_on_crash_disabled=1)
fi
if [[ ${ELISH_OWNER_LOG:-0} == 1 ]]; then
    extra_args+=(--kernel-arg elish-owner-log=1)
fi
if [[ ${ELISH_DISPLAY_CAPTURE:-0} == 1 ]]; then
    extra_args+=(--kernel-arg offline-screenshot=1)
fi
if [[ ${ELISH_LEGACY_DISPLAY:-0} == 1 ]]; then
    extra_args+=(--kernel-arg offline-mobile-graphics-load=1 --kernel-arg offline-legacy-pm=1
                 --kernel-arg offline-legacy-register=1 --kernel-arg offline-legacy-gop=1
                 --kernel-arg offline-legacy-validate=1 --kernel-arg offline-legacy-phase=4
                 --kernel-arg offline-legacy-transfer=1 --kernel-arg offline-legacy-cpu-present=1
                 --kernel-arg offline-legacy-verdict=1)
fi
if [[ ${ELISH_GPU:-0} == 1 ]]; then
    extra_args+=(--kernel-arg pipa-gpu=12 --kernel-arg sheng-fb-gpu=1)
fi
root=$(dirname -- "$(realpath -- "$out/device/drivers")")
p="$root/measurements/ufs-screen-only"
host="$root/measurements/qemu-baseline/host"
module="$out/.cache/usb-source"
kc="$root/measurements/qemu-baseline/source-trial/ipsw/21H461/kernelcache.decompressed"
u="$root/uefi-elish"
record="$p/out/elish/tree/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/pexpert/DEVELOPMENT/pe_kprintf.o.json"
export PATH="$host/sysroot/usr/bin:$host/unixnu-linux/llvm/bin:$host/ldid:$PATH"
export LD_LIBRARY_PATH="$host/sysroot/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export UNIXNU_TOOLCHAIN="$host/unixnu-linux" PYTHONDONTWRITEBYTECODE=1
# /tmp is wiped on reboot; the shim directory lives with the build so the sandbox is reproducible.
sandbox=(bwrap --dev-bind / / --overlay-src /usr/bin --overlay-src "$out/.cache/bwrap-shims" --ro-overlay /usr/bin)
"${sandbox[@]}" -- python3 "$module/scripts/build.py" --compile-record "$record" --soc soc/Sm8250.h \
    --output "$out/.cache/qud" --replace
"${sandbox[@]}" -- python3 - "$module" "$record" "$out" > "$out/build-smoke.log" 2>&1 <<'PY' || { grep -m 5 'error:' "$out/build-smoke.log"; exit 1; }
import json, os, runpy, subprocess, sys
from pathlib import Path
module, record, out = map(Path, sys.argv[1:])
flags, cwd = runpy.run_path(str(module/'scripts/build.py'))['compile_flags'](json.loads(record.read_text().rstrip().rstrip(',')))
flags += ['-DELISH_OWNER_ROOT_TRACE=' + ('1' if os.environ.get('ELISH_ROOT_POLICY_ARCHIVE') else '0')]
flags += ['-DELISH_OWNER_DATA_TRACE=' + ('1' if os.environ.get('ELISH_OWNER_DATA_SEED') else '0')]
flags += ['-DELISH_LEGACY_DISPLAY_TRACE=' + ('1' if os.environ.get('ELISH_LEGACY_DISPLAY') == '1' else '0')]
flags += ['-DELISH_GPU_TRACE=' + ('1' if os.environ.get('ELISH_GPU') == '1' else '0')]
subprocess.run(flags + ['-I'+str(module/'include'), '-c', str(out/'UsbSmoke.c'), '-o', str(out/'UsbSmoke.o')], cwd=cwd, check=True)
PY

config="$p/out/elish/.config"
saved_config=$(mktemp "$out/.config.XXXXXX")
cp -p -- "$config" "$saved_config"
trap 'mv -- "$saved_config" "$config"' EXIT
python3 - "$config" "$out" <<'PY'
import os
import sys
from pathlib import Path

config, out = map(Path, sys.argv[1:])
original = 'CONFIG_XNU_EXTRA_LD_ARCHIVES="{tree}/build/link-stubs/libLinkStubs.a"'
contents = config.read_text()
assert contents.count(original) == 1
inputs = f'{out}/UsbSmoke.o -Wl,-force_load,{out}/.cache/qud/libQcomXnuUsbDebug.a'
contents = contents.replace(original, f'{original[:-1]} {inputs}"')
owner = os.environ.get('ELISH_ROOT_POLICY_ARCHIVE')
if owner:
    for name, path in (('VERIFIED_ROOT', owner), ('NATIVE_VIRTIO_BLOCK', os.environ['ELISH_ROOT_VIRTIO_ARCHIVE'])):
        assert Path(path).is_file(), path
        contents += f'\nCONFIG_XNU_{name}_ARCHIVE="{path}"'
    for name in ('NATIVE_VIRTIO_BLOCK', 'VERIFIED_ROOT_PROBE', 'OWNER_ROOT_AUDIT', 'OWNER_ROOT_TRUST',
                 'OWNER_CACHE_MOUNT', 'OWNER_CACHE_STARTUP', 'OWNER_BOOT_MANIFEST', 'OWNER_UNION_SYSTEMOS'):
        contents += f'\nCONFIG_XNU_{name}=y'
    contents += '\nCONFIG_XNU_OWNER_ROOT_VOLUME_UUID="04769D26-2CA0-4825-B443-E2E5F88300F2"\n'
    seed = os.environ.get('ELISH_OWNER_DATA_SEED')
    if seed:
        assert Path(seed).is_file(), seed
        contents += '\nCONFIG_XNU_OWNER_DATA_MOUNT=y\nCONFIG_XNU_NATIVE_RAM_BLOCK=y'
        contents += f'\nCONFIG_XNU_OWNER_DATA_VOLUME_UUID="{os.environ["ELISH_OWNER_DATA_UUID"]}"\n'
    if os.environ.get('ELISH_LEGACY_DISPLAY') == '1':
        contents += '\nCONFIG_XNU_NATIVE_LEGACY_DISPLAY=y\n'
    if os.environ.get('ELISH_GPU') == '1':
        contents += '\nCONFIG_XNU_NATIVE_ADRENO=y\n'
config.write_text(contents)
PY
# The display archive authenticates the original IOMobileGraphicsFamily against the previous
# prelinked kernel; publish that exact candidate under the name the recipe reads.
tree="$p/out/elish/tree"
mkdir -p "$tree/build/xnu-prelink" "$tree/build/display-analysis"
ln -sfn "$p/out/elish/kernel/kernel.macho" "$tree/build/xnu-prelink/native-owner-mobile-graphics-candidate.macho"
ln -sfn "$p/out/elish/kernel/kernel.json" "$tree/build/xnu-prelink/native-owner-mobile-graphics-candidate.json"
if [[ ! -f "$tree/build/display-analysis/mobile-graphics-legacy-abi.json" ]]; then
    printf '%s\n' '{"runtime_metadata_checkpoint_sha256":"3044c2beff552911605994c0dc7aa73182066cbb5aed0b396999ceeb5a96da2b"}' > "$tree/build/display-analysis/mobile-graphics-legacy-abi.json"
fi
if [[ ${ELISH_GPU:-0} == 1 ]]; then
    export ADRENO650_DRIVER=${ELISH_ADRENO650_DRIVER:?set ELISH_ADRENO650_DRIVER to the A650 checkout}
    export ADRENO650_KITS=${ELISH_ADRENO650_KITS:-$tree/kits}
    export ADRENO650_PACKAGE="$tree/kits/elish"
fi
trust_args=(--trust-cache "$p/trustcache.bin")
addon_args=()
if [[ -n ${ELISH_GPU_ADDON:-} ]]; then
    trust_args=(--owner-trust-cache "${ELISH_OWNER_TRUST_BUNDLE:?set ELISH_OWNER_TRUST_BUNDLE}")
    addon_args=(--gpu-addon "$ELISH_GPU_ADDON")
    extra_args+=(--kernel-arg gpu-addon=1 --kernel-arg sheng-gpu-addon=1)
fi
# These extra linker inputs are not prerequisites in the legacy Makefile.
linked="$p/out/elish/tree/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837.unstripped.noctf"
if [[ -f "$linked" ]]; then
    mv -- "$linked" "$out/previous.unstripped.noctf"
fi
cd "$root/UniXNU"
"${sandbox[@]}" -- ./unixnu build kernel -D "$device" --out "$p/out" --kernelcache "$kc" > "$result/build-kernel.log" 2>&1 || { tail -55 "$result/build-kernel.log"; exit 1; }
grep -aFq 'ELISH XNU USB READY' "$p/out/elish/kernel/kernel.macho"
./unixnu build payload -D "$device" --out "$p/out" --uefi "$u" "${trust_args[@]}" --unique-chip-id 00000000000000000000000000000001 "${extra_args[@]}" "${data_args[@]}" "${addon_args[@]}" > "$result/build-payload.log" 2>&1 || { tail -35 "$result/build-payload.log"; exit 1; }
grep -Eq "^== kernel args: .*native-ufs-probe=$probe " "$result/build-payload.log"
mtype -i "$p/out/elish/payload/payload.img" ::/EFI/UniXNU/unixnu.toml | grep -qx 'timeout = 3'
./unixnu bootimg -D "$device" --out "$p/out" --uefi "$u" --fd "$u/Build/elishPkg/DEBUG_CLANGPDB/FV/SILICIUM_UEFI.fd" --dtb "$u/Resources/DTBs/elish-stock0.dtb" -o "$result/boot.img" |& tee "$result/build-boot.log"
python3 - "$result" "$probe" <<'PY'
import hashlib, json, sys
from pathlib import Path
out = Path(sys.argv[1]); image = (out/'boot.img').read_bytes()
assert b'ELISH XNU USB READY' in image and b'qcom-usb-debug=1' in image
assert f'native-ufs-probe={sys.argv[2]} '.encode() in image
if sys.argv[2] == '10':
    assert b'native-ufs-root-reset=45 ' in image and b'XNU UFS ROOT: validated NOP IN' in image
if sys.argv[2] == '0':
    assert b'native-ufs-root=1 ' in image and b'NativeUfsBlock' in image
assert hashlib.sha256(image).hexdigest() == json.loads((out/'boot.json').read_text())['image_sha256']
PY

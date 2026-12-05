#!/usr/bin/env python3
"""Boot once and capture the test marker from the same USB port on Linux."""
import argparse
import ast
import errno
import hashlib
import json
import os
from pathlib import Path
import re
import select
import subprocess
import termios
import time
import tty

OUT = Path(__file__).resolve().parent
ROOT = (OUT / 'device/drivers').resolve().parent
DEVICES = Path('/sys/bus/usb/devices')
SERIAL = '1da8d60'
MARKER = b'ELISH XNU USB READY\n'
READER = ROOT / '.cache/log-reader/elish-log-reader-early.img'
READER_SHA256 = '743e165bbf8f49f55fbfdf0e014e9516048bda268f80553ad525f5250e49f656'
NOP_IN = re.compile(rb'^NATIVE_UFS NOP: NOP IN result=00000000 ocs=0 rsp=20000001 proto=0 polls=[1-9][0-9]* isSeen=([0-9a-f]+)$')
DOORBELL_NEXT = b'XNU NOP: doorbell store next'
DOORBELL_BEFORE_DSB = b'1 XNU NOP: doorbell before trailing DSB'
DOORBELL_RETURNED = b'XNU NOP: doorbell store returned'
POLL_RETURNED = b'XNU NOP: poll returned'
ROOT_CHECK = b'NATIVE_UFS root check'
ROOT_NOP_OUT = b'XNU UFS ROOT: submitting one NOP OUT'
ROOT_NOP_IN = b'XNU UFS ROOT: validated NOP IN'
ROOT_MEDIA = re.compile(rb'^XNU UFS ROOT: APFS (OS|SystemOS) volume [0-9A-F-]{36} ready$', re.MULTILINE)


def attribute(device, name):
    try:
        return (device / name).read_text().strip()
    except OSError:
        return ''


def capture(port, original_devnum, boot, log, seconds=55):
    deadline = time.monotonic() + seconds
    observed = set()
    denied = set()
    marker_seen = False
    received = bytearray()
    while time.monotonic() < deadline:
        if boot.poll() not in (None, 0):
            return False
        devnum = attribute(port, 'devnum')
        attributes = tuple(attribute(port, name) for name in ('idVendor', 'idProduct', 'serial'))
        # sysfs attributes can disappear between reads during disconnect.
        if not devnum or devnum != attribute(port, 'devnum'):
            time.sleep(0.05)
            continue
        identity = (*attributes, devnum)
        if identity not in observed:
            print(f'USB device: {identity}', flush=True)
            observed.add(identity)
        if identity[:3] == ('18d1', 'd00d', SERIAL) and identity[3] != original_devnum:
            return marker_seen
        if identity[:3] == ('1209', '316d', 'QcomXnuUsbDebug'):
            for interface in DEVICES.glob(port.name + ':*'):
                for endpoint in interface.glob('tty/ttyACM*'):
                    node = Path('/dev') / endpoint.name
                    try:
                        fd = os.open(node, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
                    except PermissionError:
                        if node not in denied:
                            print(f'Waiting for permission to open {node}', flush=True)
                            denied.add(node)
                        continue
                    except FileNotFoundError:
                        continue
                    try:
                        tty.setraw(fd, when=termios.TCSANOW)
                        while time.monotonic() < deadline and attribute(port, 'devnum') == identity[3]:
                            if not select.select([fd], [], [], 0.5)[0]:
                                continue
                            packet = os.read(fd, 4096)
                            if not packet:
                                break
                            log.write(packet)
                            log.flush()
                            received.extend(packet)
                            if MARKER in received:
                                marker_seen = True
                    except OSError as exc:
                        if exc.errno not in (errno.EIO, errno.ENODEV):
                            raise
                    finally:
                        os.close(fd)
        time.sleep(0.05)
    return marker_seen


def recover(port, original_devnum, fastboot):
    deadline = time.monotonic() + 45
    while time.monotonic() < deadline:
        devnum = attribute(port, 'devnum')
        if devnum and devnum != original_devnum and attribute(port, 'serial') == SERIAL:
            probe = subprocess.run(fastboot + ['getvar', 'product'], capture_output=True, text=True, timeout=5)
            if probe.returncode == 0 and 'product: elish' in (probe.stderr + probe.stdout).splitlines():
                break
        time.sleep(0.25)
    else:
        raise SystemExit('elish did not re-enumerate in fastboot; ramoops was not recovered')


def read_ramoops():
    with READER.open('rb') as image:
        if hashlib.file_digest(image, 'sha256').hexdigest() != READER_SHA256:
            raise SystemExit('ramoops reader digest mismatch')
    env = dict(os.environ, READER=str(READER), OUT=str(OUT), TIMEOUT='30', ELISH_SERIAL=SERIAL)
    with (OUT / 'reader.log').open('xb') as reader_log:
        subprocess.run(['bash', ROOT / 'scripts/capture-elish-log.sh'], env=env,
                       stdout=reader_log, stderr=reader_log, timeout=200, check=True)
    with (OUT / 'LOG.BIN').open('rb') as recovered:
        for line in recovered:
            if b'ELISH USB:' in line or b'QCOM USB' in line:
                print(line.decode(errors='replace').rstrip(), flush=True)
    print('Saved LOG.BIN and STATUS.TXT', flush=True)


def report_nop():
    observed = set()
    validated = None
    for name in ('cdc.log', 'LOG.BIN'):
        lines = (OUT / name).read_bytes().splitlines()
        observed.update(lines)
        if lines.count(DOORBELL_NEXT) > 1:
            raise SystemExit(f'Multiple doorbell attempts recorded in {name}')
        if validated is not None:
            continue
        if not all(marker in lines for marker in (DOORBELL_NEXT, DOORBELL_RETURNED, POLL_RETURNED)):
            continue
        start, submit, poll = (lines.index(marker) for marker in (DOORBELL_NEXT, DOORBELL_RETURNED, POLL_RETURNED))
        if not start < submit < poll:
            continue
        for line in lines[poll + 1:]:
            match = NOP_IN.fullmatch(line)
            if match and int(match[1], 16) & 1:
                validated = f'PASS: validated NOP IN ({name}): {line.decode()}'
                break
    if validated is not None:
        print(validated, flush=True)
        return
    if POLL_RETURNED in observed:
        stage = 'poll returned without a validated NOP IN'
    elif any(line.startswith((b'XNU NOP: SMMU planning', b'XNU NOP: SMMU readback')) for line in observed):
        stage = 'SMMU stream routing failed before submission'
    elif DOORBELL_RETURNED in observed:
        stage = 'doorbell write returned; poll return not recorded'
    elif DOORBELL_BEFORE_DSB in observed:
        stage = 'CPU reached the store after the doorbell; trailing barrier return not recorded'
    elif DOORBELL_NEXT in observed:
        stage = 'reached doorbell write; its return was not recorded'
    else:
        stage = 'doorbell attempt not recorded'
    raise SystemExit(f'No validated NOP IN: {stage}; see cdc.log and LOG.BIN')


def report_root_check():
    for name in ('cdc.log', 'LOG.BIN'):
        path = OUT / name
        if not path.is_file():
            continue
        data = path.read_bytes()
        if data.count(ROOT_NOP_OUT) > 1:
            raise SystemExit(f'Multiple NOP submissions recorded in {name}')
        if ROOT_CHECK not in data:
            continue
        for line in data.splitlines():
            if line.startswith((b'XNU UFS ROOT:', ROOT_CHECK, b'userdata first=', b'block0 magic ', b'manifest status=')):
                print(line.decode(errors='replace'), flush=True)
        start, response, report = (data.find(marker) for marker in (ROOT_NOP_OUT, ROOT_NOP_IN, ROOT_CHECK))
        if 0 <= start < response < report and b'manifest status=0 windows=2\n' in data[report:]:
            return
        raise SystemExit(f'Root check did not confirm SHNGROOT with two windows; see {name}')
    raise SystemExit('Root check did not report completion; see cdc.log and LOG.BIN')


def report_root_media():
    data = (OUT / 'cdc.log').read_bytes()
    print(data.decode(errors='replace'), end='', flush=True)
    if data.count(ROOT_NOP_OUT) != 1 or data.count(ROOT_NOP_IN) != 1:
        raise SystemExit('Root transport did not confirm a single validated NOP; see cdc.log')
    if set(ROOT_MEDIA.findall(data)) != {b'OS', b'SystemOS'}:
        raise SystemExit('Root media publication incomplete; see cdc.log')


def main():
    global OUT
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--recover-only', action='store_true', help='read the last probe log without booting it again')
    parser.add_argument('--output', type=Path, default=OUT, help='directory with boot.img and boot.json; logs go here')
    parser.add_argument('--capture-seconds', type=int, default=55, help='maximum CDC collection time before recovery')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--firmware-list', action='store_true', help='expect the read-only firmware list dump instead of NOP IN')
    mode.add_argument('--root-check', action='store_true', help='expect a single validated NOP and the read-only SHNGROOT report')
    mode.add_argument('--root-media', action='store_true', help='expect both signed APFS media from the read-only UFS windows')
    args = parser.parse_args()
    OUT = args.output.resolve()
    fastboot = ['fastboot', '-s', SERIAL]
    product = subprocess.run(fastboot + ['getvar', 'product'], capture_output=True, text=True, timeout=5, check=True)
    if 'product: elish' not in (product.stderr + product.stdout).splitlines():
        raise SystemExit('expected product: elish')
    ports = [port for port in DEVICES.iterdir() if attribute(port, 'serial') == SERIAL]
    if len(ports) != 1:
        raise SystemExit('expected exactly one elish USB port')
    original_devnum = attribute(ports[0], 'devnum')
    if not original_devnum:
        raise SystemExit('could not determine the fastboot device address')
    def report_result():
        if args.root_check:
            report_root_check()
        elif args.firmware_list:
            for name in ('cdc.log', 'LOG.BIN'):
                data = (OUT / name).read_bytes()
                lines = re.findall(rb'^XNU UFS LIST: (?:UTRLBA|UTRD0)[^\r\n]+', data, re.MULTILINE)
                if len(lines) == 2:
                    print(b'\n'.join(lines).decode(), flush=True)
                    return
            raise SystemExit('Firmware list dump not recovered; see cdc.log and LOG.BIN')
        else:
            report_nop()

    if args.recover_only:
        events = (OUT / 'host.log').read_text().splitlines()
        identity = next((ast.literal_eval(line.removeprefix('USB device: ')) for line in events
                         if line.startswith('USB device: ')), ())
        if identity[:3] != ('18d1', 'd00d', SERIAL) or identity[3] == original_devnum:
            raise SystemExit('elish is still on the USB address from the probe boot')
        read_ramoops()
        report_result()
        return
    image = OUT / 'boot.img'
    with image.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
    if digest != json.loads((OUT / 'boot.json').read_text())['image_sha256']:
        raise SystemExit('boot.img digest mismatch')
    if args.firmware_list and b'native-ufs-probe=16 ' not in image.read_bytes():
        raise SystemExit('expected a read-only firmware list image (native-ufs-probe=16)')
    if args.root_check and b'native-ufs-probe=10 ' not in image.read_bytes():
        raise SystemExit('expected a read-only root check image (native-ufs-probe=10)')
    if args.root_media and b'native-ufs-root=1 ' not in image.read_bytes():
        raise SystemExit('expected a UFS root media image (native-ufs-root=1)')
    with (OUT / 'fastboot.log').open('xb') as boot_log, (OUT / 'cdc.log').open('xb') as log:
        with subprocess.Popen(['timeout', '30s', *fastboot, 'boot', str(image)], stdout=boot_log, stderr=boot_log) as boot:
            success = capture(ports[0], original_devnum, boot, log, args.capture_seconds)
            if boot.wait() != 0:
                raise SystemExit('fastboot boot failed; see fastboot.log')
    if success:
        print('PASS: received ELISH XNU USB READY', flush=True)
    recover(ports[0], original_devnum, fastboot)
    if args.root_media:
        if not success:
            raise SystemExit('XNU CDC READY marker not received; see cdc.log')
        report_root_media()
        return
    if args.root_check and success and ROOT_CHECK in (OUT / 'cdc.log').read_bytes():
        report_root_check()
        return
    read_ramoops()
    if not success:
        raise SystemExit('XNU CDC marker not received; see the recovered ramoops logs')
    report_result()


if __name__ == '__main__':
    main()

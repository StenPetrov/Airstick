"""Inspect Airstick using hidapi: python -m pip install hidapi."""
import argparse
import json
import struct
import hid

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--vid', type=lambda s: int(s, 0), default=0xCAFE)
parser.add_argument('--pid', type=lambda s: int(s, 0), default=0x4004)
parser.add_argument('--diagnostics', action='store_true', help='Read UART/CRSF diagnostic feature report')
args = parser.parse_args()
devices = hid.enumerate(args.vid, args.pid)
if not devices:
    raise SystemExit('No matching HID device found')
for info in devices:
    print(json.dumps(info, default=lambda value: value.decode(errors='replace'), indent=2))
    device = hid.device()
    try:
        device.open_path(info['path'])
        report = bytes(device.get_input_report(1, 19))
        if len(report) != 19 or report[0] != 1:
            raise RuntimeError(f'Unexpected input report: {report.hex()}')
        values = struct.unpack('<8HH', report[1:])
        print(json.dumps({'axes': values[:8], 'buttons': f'{values[8]:016b}', 'report': report.hex()}))
        if args.diagnostics:
            diagnostic = bytes(device.get_feature_report(2, 64))
            if len(diagnostic) != 64 or diagnostic[:2] != b'\x02\x01':
                raise RuntimeError(f'Unexpected diagnostic report: {diagnostic.hex()}')
            names = ['uart_bytes', 'rc_frames', 'crc_errors', 'length_errors', 'partial_timeouts',
                     'discarded_bytes', 'other_frames', 'overflows', 'uart_errors', 'last_byte_age_ms']
            result = dict(zip(names, struct.unpack_from('<10I', diagnostic, 4)))
            result.update(rx_gpio=diagnostic[2], link_state=diagnostic[3],
                          recent_bytes=diagnostic[44:60].hex(), uptime_ms=struct.unpack_from('<I', diagnostic, 60)[0])
            print(json.dumps(result, indent=2))
    finally:
        device.close()

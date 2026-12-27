#!/usr/bin/env python3
"""Build a KGP2 application from a K32HOST client EXE, independently of DOS."""
import argparse
from pathlib import Path
import re
import struct


def _check(condition, message):
    if not condition:
        raise ValueError(message)


def checksum(data):
    """FNV-1a of the whole package except its own eight-byte checksum field."""
    h = 2166136261
    for region in (data[:48], data[56:]):
        for byte in region:
            h = ((h ^ byte) * 16777619) & 0xffffffff
    return h


def package(exe, app_id, title, version=1, icon=0, extension=''):
    """Return an installable KGP2 containing an unchanged ELF overlay."""
    _check(re.fullmatch('KX[A-Z0-9]{6}', app_id), 'ID must be KX plus six uppercase letters or digits')
    _check(re.fullmatch('[ -~]{1,19}', title) and title.strip(), 'title must be 1..19 printable ASCII characters')
    _check(1 <= version <= 0xffffffff, 'version must be a positive 32-bit integer')
    _check(0 <= icon <= 10, 'icon must be in 0..10')
    _check(extension in ('', 'TXT', 'BMP', 'CSV'), 'supported associations are TXT, BMP and CSV')
    _check(len(exe) >= 96 and exe[:2] == b'MZ' and exe[28:40] == b'K386APP1\x00\x01\x03\x00',
           'not a packaged K386 application')
    magic, abi, size, offset, length, features = struct.unpack_from('<8sHHIII', exe, 72)
    _check(magic == b'K32EXE01' and abi in (257, 258) and size == 24, 'unsupported PM32 client ABI')
    _check(not features & ~1007 and features & 32 and
           (not features & 128 or features & 96 == 96) and
           (not features & 512 or abi == 258 and features & 256), 'unsupported K32HOST client features')
    tail, pages, reloc, header = struct.unpack_from('<4H', exe, 2)
    load = (pages - 1) * 512 + (tail or 512)
    _check(not reloc and header == 6 and 96 < load <= min(offset, 160) and
           exe[24:26] == b'\x60\x00', 'unsupported MZ stub layout')
    _check(length >= 52 and offset + length == len(exe) and
           exe[offset:offset+7] == b'\x7fELF\x01\x01\x01', 'invalid ELF overlay')
    _check(224 + length <= 65536, 'package exceeds 64 KiB')
    resource = exe[offset-24:offset]
    have_resources = offset >= load + 24 and resource[:8] == b'K32RES01'
    _check(abi == 257 or have_resources, 'ABI 258 requires K32RES01')
    out = bytearray(224 + length)
    out[:load] = exe[:load]
    out[40:72] = app_id.encode('ascii').ljust(32, b'\0')
    struct.pack_into('<I', out, 84, 224)
    struct.pack_into('<4sII20s4s', out, 160, b'KGP2', version, icon,
                     title.encode('ascii'), extension.encode('ascii'))
    if have_resources:
        out[200:224] = resource
    out[224:] = exe[offset:]
    out[48:56] = f'{checksum(out):08X}'.encode('ascii')
    return bytes(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('output', type=Path, help='APPS filename, e.g. KXCSV001.KGP')
    parser.add_argument('--title', required=True)
    parser.add_argument('--version', type=int, default=1)
    parser.add_argument('--icon', type=int, default=0)
    parser.add_argument('--extension', choices=('TXT', 'BMP', 'CSV'), default='')
    args = parser.parse_args()
    if args.output.suffix != '.KGP':
        parser.error('output filename must end in .KGP')
    try:
        content = package(args.exe.read_bytes(), args.output.stem, args.title, args.version, args.icon, args.extension)
    except ValueError as err:
        parser.error(str(err))
    args.output.write_bytes(content)


if __name__ == '__main__':
    main()

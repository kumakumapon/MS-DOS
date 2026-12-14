"""Build the read-only APPS catalog and the matching legacy boot fallback."""
import re
import struct
import sys
from pathlib import Path


def catalog(source):
    entries = []
    for line in source.read_text(encoding='utf-8').splitlines():
        if not line or line.startswith('#'):
            continue
        name, japanese, icon, command, types = line.split('\t')
        flags = {'-': 0, 'TXT': 1, 'BMP': 2, 'TXT,BMP': 3}[types]
        if not re.fullmatch(r'[A-Z0-9_-]{1,8}\.EXE', command) and (command != 'KGEDIT.EXE memo' or flags):
            raise ValueError(command)
        ja = japanese.encode('shift_jis')
        if not (0 <= int(icon) < 11 and 0 < len(name) < 20 and 0 < len(ja) < 24
                and name.isascii() and name.isprintable() and japanese.isprintable()):
            raise ValueError(line)
        entries.append(struct.pack('<BBBB20s24s20s', len(entries), int(icon), flags, 0,
                                   name.encode(), ja, command.encode()))
    if not 11 <= len(entries) <= 12 or not all(any(row[2] & flag for row in entries) for flag in (1, 2)):
        raise ValueError('Expected 11 or 12 applications and TXT and BMP handlers')
    data = b'KGA1' + b''.join(entries)
    checksum = 2166136261
    for byte in data:
        checksum = (checksum ^ byte) * 16777619 & 0xffffffff
    return data + struct.pack('<I', checksum)


if __name__ == '__main__':
    data = catalog(Path(sys.argv[1]))
    destination = Path(sys.argv[2])
    (destination/'KGAPPS.DAT').write_bytes(data)
    with (destination/'registry-data.h').open('w') as output:
        output.write('static const ShellApp defaults[]={\n')
        for at in range(4, len(data)-4, 68):
            slot, icon, flags, _, *fields = struct.unpack_from('<BBBB20s24s20s', data, at)
            strings = ['"' + ''.join('\\x%02x' % c for c in s.rstrip(b'\0')) + '"' for s in fields]
            output.write('{ACT_CALCULATOR+%d,%d,%d,0,%s},\n' % (slot, icon, flags, ','.join(strings)))
        output.write('};\n')

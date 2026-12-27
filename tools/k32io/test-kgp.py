"""Create a deterministic client package using the public packer for test-stream."""
from pathlib import Path
import struct
import sys
from importlib.util import module_from_spec, spec_from_file_location


def load(script):
    path = Path(__file__).resolve().parent / script
    spec = spec_from_file_location(path.stem, path)
    module = module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    pm32 = load('../k38632/package.py')
    kgp = load('../kgui32/kgp.py')
    # A single read-only 32-bit segment containing RET. Include a second
    # data chunk to exercise streamed checksums and fault injection.
    elf = bytearray(7103)
    struct.pack_into('<16sHHIIIIIHHHHHH', elf, 0, b'\x7fELF\x01\x01\x01', 2, 3, 1,
                     0x800000, 52, 0, 0, 52, 32, 1, 0, 0, 0)
    struct.pack_into('<8I', elf, 52, 1, 96, 0x800000, 0, 1, 1, 5, 16)
    elf[96] = 0xc3
    for abi, heap in ((257, 0), (257, 65536), (258, 65536)):
        exe = pm32.package(elf, abi, 295, client=True, heap_budget=heap)
        packed = kgp.package(exe, 'KXCSV001', 'CSV Viewer', version=1, icon=4, extension='CSV')
        assert packed[224:] == elf
        assert struct.unpack_from('<I', packed, 84)[0] == 224
        assert int(packed[48:56], 16) == kgp.checksum(packed)
        if heap:
            assert packed[200:224] == exe[-len(elf)-24:-len(elf)]
    for changes in [{'app_id': 'KGTIMER'}, {'app_id': 'KX/..ZIP'}, {'title': 'a'*20},
                    {'title': '\x00'}, {'icon': 11}, {'extension': 'EXE'}, {'version': 0},
                    {'exe': pm32.package(elf, 257, 15)}, {'exe': exe[:-1]},
                    {'exe': pm32.package(elf + bytes(65536), 257, 295, client=True)}]:
        args = dict(exe=exe, app_id='KXCSV001', title='CSV Viewer')
        args.update(changes)
        try:
            kgp.package(**args)
        except ValueError:
            continue
        raise AssertionError(f'accepted invalid fields {changes.keys()}')
    Path(sys.argv[1]).write_bytes(packed)


if __name__ == '__main__':
    main()

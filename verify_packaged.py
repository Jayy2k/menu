"""Host check for this trusted, locally built module only; executes its code."""

import ctypes as c
import mmap
import platform
import struct as s
import sys
from pathlib import Path


def verify(prx):
    assert platform.system() == "Linux" and platform.machine() == "x86_64"
    assert prx[:4] == bytes.fromhex("4f153d1d")
    assert s.unpack_from("<Q", prx, 16)[0] == len(prx)
    count = s.unpack_from("<H", prx, 24)[0]
    elf = 32 + count * 32
    assert prx[elf:elf + 8] == b"\x7fELF\x02\x01\x01\x09"
    assert s.unpack_from("<HH", prx, elf + 16) == (0xfe18, 0x3e)
    phoff = s.unpack_from("<Q", prx, elf + 32)[0]
    entsize, phnum = s.unpack_from("<HH", prx, elf + 54)
    headers = [
        s.unpack_from("<II6Q", prx, elf + phoff + i * entsize)
        for i in range(phnum)
    ]
    payloads = {}
    for i in range(count):
        flags, offset, size, memory_size = s.unpack_from("<4Q", prx, 32 + i * 32)
        if flags & (1 << 11):
            index = (flags >> 20) & 0xffff
            assert size == memory_size == headers[index][5]
            assert offset + size <= len(prx)
            payloads[index] = prx[offset:offset + size]

    dynlib_index = next(i for i, h in enumerate(headers) if h[0] == 0x61000000)
    dynlib = payloads[dynlib_index]
    dynamic = next(h for h in headers if h[0] == 2)
    dyn_offset = dynamic[2] - headers[dynlib_index][2]
    tags = dict(s.iter_unpack("<QQ", dynlib[dyn_offset:dyn_offset + dynamic[5]]))
    strings = tags[0x61000035]
    assert dynlib[strings + tags[1]:].split(b"\0", 1)[0] == b"libkernel.prx"
    assert tags[0x61000031] == 0  # No non-PLT relocations for this module.
    assert tags[0x6100002d] == 24
    slot, info, addend = s.unpack_from("<QQq", dynlib, tags[0x61000029])
    assert info & 0xffffffff == 7 and addend == 0
    symbol = tags[0x61000039] + 24 * (info >> 32)
    name = strings + s.unpack_from("<I", dynlib, symbol)[0]
    # OpenOrbis NID for sceKernelSendNotificationRequest, imported from libkernel.
    assert dynlib[name:].split(b"\0", 1)[0] == b"zl7hupSO0C0#B#B"

    mapped = [(i, h) for i, h in enumerate(headers) if h[0] in (1, 0x61000010)]
    limit = max(h[3] + h[6] for _, h in mapped)
    calls = []

    @c.CFUNCTYPE(c.c_int, c.c_int, c.c_void_p, c.c_size_t, c.c_int)
    def notification(device, request, size, blocking):
        calls.append((device, c.string_at(request, size), blocking))
        return 37  # Distinct test value to check propagation.

    with mmap.mmap(-1, limit, prot=mmap.PROT_READ | mmap.PROT_WRITE) as image:
        base = c.addressof(c.c_char.from_buffer(image))
        for index, (_, _, _, addr, _, size, _, _) in mapped:
            image[addr:addr + size] = payloads[index]
        assert any(h[0] == 0x61000010 and h[3] <= slot <= h[3] + h[6] - 8
                   for _, h in mapped)
        s.pack_into("<Q", image, slot, c.cast(notification, c.c_void_p).value)
        init = tags[12]  # DT_INIT is the dynamic module's start address.
        text = next(h for _, h in mapped if h[1] & 1)
        assert text[3] <= init < text[3] + text[5]
        assert not text[3] % mmap.PAGESIZE and not text[6] % mmap.PAGESIZE
        protect = c.CDLL(None, use_errno=True).mprotect
        protect.argtypes = (c.c_void_p, c.c_size_t, c.c_int)
        assert protect(base + text[3], text[6], mmap.PROT_READ | mmap.PROT_EXEC) == 0
        start = c.CFUNCTYPE(c.c_int, c.c_size_t, c.c_void_p, c.c_void_p)(base + init)
        assert start(0, None, None) == 37

    expected = bytearray(0xc30)
    s.pack_into("<i", expected, 16, -1)
    expected[0x2d:0x37] = b"PRX loaded"
    assert calls == [(0, bytes(expected), 0)]
    print('PASS: packaged PRX startup sent "PRX loaded" once to mocked libkernel')


if __name__ == "__main__":
    verify(Path(sys.argv[1]).read_bytes())

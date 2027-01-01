# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Verify a RAM GOP diagnostic frame and serialize only visible pixels to PNG."""
import hashlib
import re
import struct
import zlib

# Width, height, stride in pixels, CRC-32 of all BGRX bytes including row padding,
# SHA-256 of the same bytes. These are lab fixtures, not measured boot timings.
MODES = (
    (1440, 2960, 1472, '498D7D99', 'ed1107d36fa871b45d8382f968722d60129760f90f3f48cc9dec22d18ef2f891'),
    (1080, 2220, 1088, 'E57C51AB', '6a7335d043240201f7103c4b2d85558c156e34a33d91f525ae7c2c8db66952f6'),
    (720, 1480, 768, '2545FEEB', 'b36d73f7c983c86198741836d3cf28075f3184e5695a4ce75874ef5c05ebd75b'),
)


def check_log(log):
    expected = [f'CROWN GOP: {w}x{h} stride={s} bytes={s*h*4} crc={crc}'
                for w,h,s,crc,_ in MODES]
    actual = [line for line in log.splitlines() if re.match(r'CROWN GOP: [0-9]', line)]
    marker = re.findall(r'^CROWN GOP PASS: RAM only at 0x([0-9a-fA-F]+)$', log, re.M)
    if ('CROWN GOP: RAM only, install Success' not in log or actual != expected or len(marker) != 1):
        raise ValueError('Incomplete RAM GOP results or a CRC mismatch')
    base = int(marker[0], 16)
    if base % 4096 or not (0xa3001000 <= base <= 0xb2fc0000 - MODES[0][2]*MODES[0][1]*4 - 4096):
        raise ValueError('GOP allocation outside the private pool')
    return base


def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind+data))


def frame(data, index, output=None):
    w, h, pitch, crc, digest = MODES[index]
    if (len(data) != pitch*h*4 or f'{zlib.crc32(data):08X}' != crc or
            hashlib.sha256(data).hexdigest() != digest):
        raise ValueError(f'Unexpected mode {index} frame')
    encoded = bytearray()
    for y in range(h):
        offset = y*pitch*4
        end = offset + w*4
        if data[end:offset+pitch*4] != b'\xa5' * (pitch-w)*4:
            raise ValueError(f'Row padding changed on line {y}')
        if output:
            rgb = bytearray(w*3)
            rgb[0::3] = data[offset+2:end:4]
            rgb[1::3] = data[offset+1:end:4]
            rgb[2::3] = data[offset:end:4]
            encoded.append(0)
            encoded.extend(rgb)
    if output:
        header = struct.pack('>2I5B', w, h, 8, 2, 0, 0, 0)
        output.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) +
                           chunk(b'IDAT', zlib.compress(encoded, 6)) + chunk(b'IEND', b''))
    return dict(width=w, height=h, pitch_pixels=pitch, size_bytes=len(data),
                crc32=crc, sha256=digest, padding_intact=True)

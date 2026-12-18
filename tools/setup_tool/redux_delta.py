"""Build a private setup resource from two verified developer packs."""

import struct


def build_delta(base: bytes, target: bytes) -> bytes:
    # Index every 16th base byte, then search at every target byte so a
    # relocated asset still refers back to the user-generated original.
    block = 16
    index = {base[i : i + block]: i for i in range(len(base) - block, -1, -block)}
    result = bytearray()
    pending = pos = 0
    while pos + block <= len(target):
        start = index.get(target[pos : pos + block])
        if start is None:
            pos += 1
            continue
        left = pos
        while left > pending and start and base[start - 1] == target[left - 1]:
            left -= 1
            start -= 1
        pos += block
        while pos < len(target) and start + pos - left < len(base) and base[start + pos - left] == target[pos]:
            pos += 1
        result.extend(struct.pack("<III", left - pending, start, pos - left))
        result.extend(target[pending:left])
        pending = pos
    if pending < len(target):
        result.extend(struct.pack("<III", len(target) - pending, 0, 0))
        result.extend(target[pending:])
    return bytes(result)

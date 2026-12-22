"""PSI arrangement frame bundling.

Takes .arr.lzhal files (HALLZ2-compressed tile arrangements), splits them
into 8-frame bundles, compresses each bundle independently, and writes a
.arr.bundled format for streaming decompression in the C port.

Bundled format:
    uint8_t  frames_per_bundle      // always 8
    uint8_t  total_frames
    uint16_t bundle_count           // ceil(total_frames / frames_per_bundle)
    uint16_t offsets[bundle_count+1] // byte offsets from start of data section
    uint8_t  data[]                 // concatenated HALLZ2-compressed bundles
All multi-byte values are little-endian.
"""

import struct
from pathlib import Path

from ebtools.hallz import compress, decompress

FRAME_SIZE = 0x400  # 1024 bytes per arrangement frame
FRAMES_PER_BUNDLE = 8
NUM_ARRANGEMENTS = 34  # 0-33


def bundle_arrangement(raw: bytes) -> bytes:
    """Return a decompressed arrangement in the .arr.bundled format."""
    total_frames = len(raw) // FRAME_SIZE
    if len(raw) % FRAME_SIZE != 0:
        raise ValueError(f"decompressed size {len(raw)} is not a multiple of {FRAME_SIZE}")
    bundle_size = FRAMES_PER_BUNDLE * FRAME_SIZE
    bundles = [compress(raw[pos : pos + bundle_size]) for pos in range(0, len(raw), bundle_size)]
    # Offsets from the start of the data section, then the total data size.
    offsets = [0]
    for data in bundles:
        offsets.append(offsets[-1] + len(data))
    header = struct.pack("<BBH", FRAMES_PER_BUNDLE, total_frames, len(bundles))
    return header + struct.pack(f"<{len(offsets)}H", *offsets) + b"".join(bundles)


def pack_bundled_arrangements(input_dir: Path, output_dir: Path) -> int:
    """Convert .arr.lzhal files to .arr.bundled format.

    Parameters
    ----------
    input_dir
        Directory containing N.arr.lzhal files (e.g. asm/bin/psianims/arrangements/).
    output_dir
        Directory to write N.arr.bundled files.

    Returns
    -------
    int
        Number of files processed.
    """
    output_dir.mkdir(parents=True, exist_ok=True)
    count = 0

    for i in range(NUM_ARRANGEMENTS):
        lzhal_path = input_dir / f"{i}.arr.lzhal"
        if not lzhal_path.exists():
            continue

        raw = decompress(lzhal_path.read_bytes())
        (output_dir / f"{i}.arr.bundled").write_bytes(bundle_arrangement(raw))
        count += 1

    return count

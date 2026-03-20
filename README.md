# H.264 NAL Parser

A header-only C++20 H.264 NAL unit parser that handles both Annex B and AVCC
bitstream formats, and fully parses SPS / PPS / Slice Header syntax elements.

## Features

- **Annex B** splitter (start code `00 00 00 01` / `00 00 01`)
- **AVCC** splitter (length-prefixed, used in MP4/MOV)
- Emulation prevention byte removal
- Full **SPS** parsing (resolution, profile, level, ref frames, VUI/fps)
- Full **PPS** parsing (entropy mode CABAC/CAVLC, QP, FMO)
- **Slice Header** parsing (frame type I/P/B, frame_num, POC)
- Event-driven callback API
- Zero dependencies (header-only, C++20 `std::span`)

## Project Structure

```
h264_nal_parser/
├── include/
│   ├── bit_reader.h       # Exp-Golomb ue(v)/se(v) bit reader
│   ├── nal_types.h        # NAL header, SPS, PPS, SliceHeader structs
│   ├── nal_splitter.h     # Annex B + AVCC splitters
│   ├── sps_pps_parser.h   # SPS / PPS / SliceHeader parsers
│   └── h264_parser.h      # Top-level facade with stats + callbacks
├── src/
│   └── main.cpp           # CLI tool: parse a .264 file and print info
├── test/
│   └── test_parser.cpp    # Google Test unit tests
└── CMakeLists.txt
```

## Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

## Usage

```bash
# Parse a raw Annex B file and print NAL summary
./build/h264_parser input.264

# Verbose mode: print every frame type
./build/h264_parser input.264 --verbose
```

Sample output:
```
File size: 1245184 bytes

[SPS] offset=0x0
      Profile: High  Level: 40
      Resolution: 1920x1080
      Ref frames: 4  ChromaFmt: 1
[PPS] offset=0x1c  entropy=CABAC
[IDR] frame=0  frame_num=0  poc=0
[P]   frame=1  frame_num=1  poc=2
[P]   frame=2  frame_num=2  poc=4
...
── Summary ─────────────────────────
SPS[0] High L40  1920x1080  ref_frames=4  chroma=1
SPS=1  PPS=1  IDR=1  NonIDR=299  SEI=12  Total frames=300
```

## Run Tests

```bash
cmake --build build --target test_parser
cd build && ctest --output-on-failure
```

## Key Concepts

| Component | RFC / Spec section | Notes |
|---|---|---|
| `BitReader::readUE()` | H.264 §9.1 | Exp-Golomb ue(v) |
| `BitReader::readSE()` | H.264 §9.1 | Exp-Golomb se(v) |
| `AnnexBSplitter` | H.264 Annex B | Byte stream format |
| `AVCCSplitter` | ISO 14496-15 §5.3.4.2 | AVCC / AVC1 box |
| `SPSParser` | H.264 §7.3.2.1 | seq_parameter_set_rbsp() |
| `PPSParser` | H.264 §7.3.2.2 | pic_parameter_set_rbsp() |

## What's NOT Implemented (by design)

- Macroblock layer parsing (would require full CAVLC/CABAC decoder)
- Actual frame reconstruction / decoding
- B-frame reference list reordering
- SEI message parsing (timing info, etc.)

These are left out intentionally — the goal is metadata extraction
(resolution, codec info, frame types) suitable for a muxer, player
probe, or RTP packetizer, not a full software decoder.

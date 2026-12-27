# Compression Library

[![Build and Test](https://github.com/jtrefon/compressionlib/actions/workflows/build-test.yml/badge.svg)](https://github.com/jtrefon/compressionlib/actions/workflows/build-test.yml)
[![Release](https://github.com/jtrefon/compressionlib/actions/workflows/release.yml/badge.svg)](https://github.com/jtrefon/compressionlib/actions/workflows/release.yml)
[![License: Apache-2.0](https://img.shields.io/badge/License-Apache--2.0-blue.svg)](LICENSE)

A high-performance C++17 file compression library and `.cza` archive engine,
built on a hexagonal (ports & adapters) architecture: a stable facade, a
registry-driven codec set, typed errors, and quality gates that include golden
format fixtures and deterministic fuzz tests.

## Scope

This repository is the **engine**: the CompressionLib library, its reference
CLI (`compress_app`), the `.cza` archive engine, quality gates, and release
packaging. Desktop UIs consume it as a pinned dependency from separate
repositories — see [the separation proposal](docs/repo-separation-proposal.md)
and [the porting guide](docs/PORTING.md).

## Features

**Codecs** (discovered at runtime through `CodecRegistry`):

- **Optimized** (default): multi-strategy pipeline that picks the best result,
  including a Deflate-style LZ77 + Huffman variant
- **BWT**: Burrows–Wheeler transform with MTF and an adaptive arithmetic backend
- **BWT2**: pipeline codec — BWT → RLE → arithmetic coding
- **ANS**: static rANS entropy coder (ryg_rans scheme) at near-Huffman speeds
- **Arithmetic**: adaptive order-1 range coder approaching the entropy limit
- **Huffman**, **LZ77** (hash-based match finder, 64 KiB window)
- **Ultra / Extreme**: BWT-based pipelines with LZ77 stages for maximum ratio
- **Null / RLE**: reference and test codecs (not CLI-selectable)

**Archive engine** (`.cza`): block-indexed, CRC32-verified per block,
random-access extraction, path-traversal-safe. Library-level API
(`ArchiveService`) — no CLI verb yet.

**Engineering properties**:

- Chunk-parallel compression through an injectable executor
  (`--threads 1..1024`; single-threaded by default for the best ratio)
- Typed error hierarchy (`core::CompressionError` family); the library never
  writes to stdout/stderr — progress is published on an `EventBus`
- Hostile-input hardened: bounded headers, checksums on every container,
  deterministic fuzz gates, golden format fixtures, ASan/UBSan in CI

## Quick start (library)

```cpp
#include <compression/app/CompressionService.hpp>

#include <iostream>

int main() {
  compression::CompressionService service;

  // Compress a file. Default options: Optimized codec, single-threaded.
  // Set options.threads = 0 for hardware concurrency, or options.codec
  // (a format::AlgorithmID) to pick a codec explicitly.
  compression::CompressionOptions options;
  const compression::CompressResult result =
      service.compressFile("input.bin", "output.cpro", options);
  std::cout << result.inBytes << " -> " << result.outBytes << " bytes\n";

  // Decompress: the container header identifies the codec; CRC32 is verified.
  service.decompressFile("output.cpro", "restored.bin");
  return 0;
}
```

Archives go through `ArchiveService` (create / list / verify / extract) —
see [`examples/consumer/main.cpp`](examples/consumer/main.cpp) for a full
compilable smoke test of both.

## Consuming CompressionLib

FetchContent, pinned to an exact tag (never a branch):

```cmake
include(FetchContent)
FetchContent_Declare(
    compressionlib
    GIT_REPOSITORY https://github.com/jtrefon/compressionlib.git
    GIT_TAG        v2.0.0
)
FetchContent_MakeAvailable(compressionlib)
target_link_libraries(your_app PRIVATE CompressionLib::compression)
```

Or `find_package(CompressionLib REQUIRED)` against an installed tree. Both
modes are exercised by [`examples/consumer/`](examples/consumer/); see
[docs/PORTING.md](docs/PORTING.md).

## Building this repository

Prerequisites: a C++17 compiler (GCC 8+, Clang 7+, MSVC 2019+), CMake 3.15+,
and Git.

```bash
git clone https://github.com/jtrefon/compressionlib.git
cd compressionlib
mkdir build && cd build
cmake -DCOMPRESSIONLIB_BUILD_TESTS=ON -DCOMPRESSIONLIB_BUILD_APPS=ON ..
cmake --build . -j$(nproc)
```

Apps and tests default to OFF, so FetchContent consumers get the library
only.

## Running tests

```bash
cd build
ctest --output-on-failure              # or run the binary directly:
./tests/compression_tests
./tests/compression_tests --gtest_filter="ArchiveTest.*"
```

The suite includes golden format gates (byte-identical fixtures for the ANS,
BWT2 pipeline, and CPRO frames), deterministic mutation fuzz gates for every
registered codec and for the `.cza` format, and hostile-input probes. CI runs
the full suite under ASan/UBSan.

## Benchmarks

```bash
./app/compression_benchmark             # full run: 9 codecs x 5 workloads
./app/compression_benchmark --quick     # 4 core codecs, text + src tree
./app/compression_benchmark --threads=8 # multithreaded variant
```

Results and methodology: [BENCHMARKS.md](BENCHMARKS.md).

## Command-line utility

```bash
# Compress a file (strategy is the second argument; "default" = Optimized)
./app/compress_app compress bwt input.txt output.cpro

# Decompress (the strategy argument is ignored — the container is self-describing)
./app/compress_app decompress ignored output.cpro restored.txt

# Thread count: 1..1024, default 1 (single-threaded = best ratio)
./app/compress_app compress lz77 input.txt output.cpro --threads 4
./app/compress_app compress lz77 input.txt output.cpro --no-threads
```

Available strategies: `default` (optimized), `optimized`, `lz77`, `huffman`,
`bwt`, `bwt2`, `ultra`, `extreme`, `arithmetic`, `ans`. (`null` and `rle` are
reference codecs and intentionally not selectable.)

## API documentation

The supported public surface is the facades (`CompressionService`,
`ArchiveService`), `CodecRegistry`, and the core ports (`compression/core/*`).
Legacy codec headers live under `compression/codec/legacy/` and are **not
installed** — they are implementation details behind the registry.

All codecs implement `ICompressor::compress()` / `decompress()`. Errors are
typed (`core::CorruptDataError`, `core::ConfigurationError`, …) and derive
from `std::runtime_error` for 1.x compatibility.

Generate API docs with Doxygen (requires `doxygen` on PATH):

```bash
cmake --build build --target doc
# then open docs/doxygen/html/index.html
```

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) and
[CODE_REVIEW_CHECKLIST.md](CODE_REVIEW_CHECKLIST.md). Every change needs
tests, a green suite (including the fuzz and golden gates), and no new
warnings under `-Wall -Wextra`.

## License

Apache License 2.0 — see [LICENSE](LICENSE) and [NOTICE](NOTICE), which
includes attributions for the benchmark data assets in `data/`.

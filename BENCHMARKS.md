# Compression Benchmark Results

Regenerated 2026-12-27 from real runs of `./app/compression_benchmark`
(full run: 9 codecs x 5 workloads, `--threads=1`) plus `--quick` runs at
`--threads=1` and `--threads=10` for the multithreading comparison.

**Hardware**: Linux x86_64, 24 threads, GCC 15.2, Release build.
**Regenerate**: `./app/compression_benchmark` (full) and
`./app/compression_benchmark --quick --threads=10` (MT table).

Notes:

- Null and RLE are excluded: reference codecs (Null is a passthrough, RLE
  expands incompressible data ~2x) — they measure nothing useful here.
- Ratios are deterministic; every codec round-trips byte-identically
  (enforced by the golden and fuzz gates). Times are single runs.
- The Binary workload is the benchmark executable itself — its size varies
  per build, so its numbers move between regenerations.

## Aggregate (all workloads, single-threaded)

Sorted by ratio. The aggregate is dominated by the WAV workload (9.9 MB of
the 19.4 MB total), where every codec sits above 91% — read the per-file
tables for the interesting differences.

| Algorithm | Ratio (%) | Compressed / Original (bytes) |
|-----------|-----------|-------------------------------|
| Optimized | 69.85 | 13,525,134 / 19,363,551 |
| Extreme   | 69.85 | 13,525,141 / 19,363,551 |
| Ultra     | 69.85 | 13,525,151 / 19,363,551 |
| BWT       | 70.43 | 13,637,137 / 19,363,551 |
| BWT2      | 72.05 | 13,951,474 / 19,363,551 |
| Arithmetic| 75.57 | 14,633,193 / 19,363,551 |
| Huffman   | 81.47 | 15,776,354 / 19,363,551 |
| LZ77      | 90.84 | 17,590,605 / 19,363,551 |
| ANS       | 99.06 | 19,182,083 / 19,363,551 |

## Text (6.2 MB)

File: `test.txt` (Project Gutenberg, "Sherlock Holmes")
Size: 6488663 bytes

| Algorithm | Compressed Size (bytes) | Ratio (%) | Compress Time (ms) | Decompress Time (ms) |
|-----------|-------------------------|-----------|--------------------|----------------------|
| Huffman   | 3683421 | 56.77 | 367 | 120 |
| LZ77      | 3544158 | 54.62 | 679 | 26 |
| BWT       | 1702891 | 26.24 | 5831 | 680 |
| BWT2      | 2306681 | 35.55 | 5821 | 655 |
| Arithmetic| 2873028 | 44.28 | 344 | 388 |
| ANS       | 6008698 | 92.60 | 49 | 209 |
| Optimized | 1702892 | 26.24 | 8994 | 664 |
| Ultra     | 1702895 | 26.24 | 20459 | 649 |
| Extreme   | 1702893 | 26.24 | 11987 | 621 |

## JPEG Image (2.3 MB)

File: `faizur-rehman-xqh-RlfJVx4-unsplash.jpg` (Unsplash, see NOTICE)
Size: 2372325 bytes

| Algorithm | Compressed Size (bytes) | Ratio (%) | Compress Time (ms) | Decompress Time (ms) |
|-----------|-------------------------|-----------|--------------------|----------------------|
| Huffman   | 2371052 | 99.95 | 337 | 95 |
| LZ77      | 2666833 | 112.41 | 313 | 6 |
| BWT       | 2403498 | 101.31 | 1000 | 360 |
| BWT2      | 2411076 | 101.63 | 862 | 345 |
| Arithmetic| 2367879 | 99.81 | 177 | 230 |
| ANS       | 2364660 | 99.68 | 15 | 90 |
| Optimized | 2371053 | 99.95 | 2936 | 94 |
| Ultra     | 2371057 | 99.95 | 4871 | 94 |
| Extreme   | 2371055 | 99.95 | 3347 | 95 |

## WAV Audio (9.4 MB)

File: `835222__silverillusionist__ascendancy-music-sample.wav` (Freesound,
CC-BY 4.0, see NOTICE)
Size: 9878444 bytes

| Algorithm | Compressed Size (bytes) | Ratio (%) | Compress Time (ms) | Decompress Time (ms) |
|-----------|-------------------------|-----------|--------------------|----------------------|
| Huffman   | 9255342 | 93.69 | 1248 | 364 |
| LZ77      | 11112911 | 112.50 | 1407 | 30 |
| BWT       | 9334904 | 94.50 | 8522 | 1917 |
| BWT2      | 8993847 | 91.05 | 7510 | 1745 |
| Arithmetic| 9082914 | 91.95 | 717 | 890 |
| ANS       | 10327887 | 104.55 | 73 | 388 |
| Optimized | 9255343 | 93.69 | 15355 | 345 |
| Ultra     | 9255347 | 93.69 | 30245 | 345 |
| Extreme   | 9255345 | 93.69 | 18116 | 338 |

## Source Tree (C++ src)

File: `src`
Size: 152223 bytes

| Algorithm | Compressed Size (bytes) | Ratio (%) | Compress Time (ms) | Decompress Time (ms) |
|-----------|-------------------------|-----------|--------------------|----------------------|
| Huffman   | 95180 | 62.53 | 8 | 2 |
| LZ77      | 47938 | 31.49 | 10 | 1 |
| BWT       | 32167 | 21.13 | 35 | 9 |
| BWT2      | 44804 | 29.43 | 34 | 8 |
| Arithmetic| 68101 | 44.74 | 8 | 9 |
| ANS       | 94905 | 62.35 | 1 | 4 |
| Optimized | 32168 | 21.13 | 87 | 9 |
| Ultra     | 32171 | 21.13 | 159 | 9 |
| Extreme   | 32169 | 21.13 | 92 | 9 |

## Binary (Executable)

File: `compression_benchmark` (size varies per build)
Size: 471896 bytes

| Algorithm | Compressed Size (bytes) | Ratio (%) | Compress Time (ms) | Decompress Time (ms) |
|-----------|-------------------------|-----------|--------------------|----------------------|
| Huffman   | 371359 | 78.70 | 29 | 8 |
| LZ77      | 218765 | 46.36 | 32 | 2 |
| BWT       | 163677 | 34.68 | 227 | 40 |
| BWT2      | 195066 | 41.34 | 137 | 29 |
| Arithmetic| 241271 | 51.13 | 24 | 29 |
| ANS       | 385933 | 81.78 | 3 | 13 |
| Optimized | 163678 | 34.69 | 412 | 41 |
| Ultra     | 163681 | 34.69 | 792 | 40 |
| Extreme   | 163679 | 34.69 | 416 | 40 |

## Multithreading (`--quick`, text workload)

Single-threaded (default) vs `--threads=10`, text file (6.2 MB):

| Algorithm | Ratio 1T -> 10T | Compress 1T -> 10T (ms) | Speedup |
|-----------|-----------------|-------------------------|---------|
| BWT       | 26.24 -> 28.59 (+2.35 pp) | 5007 -> 299 | 16.8x |
| Optimized | 26.24 -> 28.59 (+2.35 pp) | 7982 -> 669 | 11.9x |
| Huffman   | 56.77 -> 56.56 (-0.21 pp) | 349 -> 54 | 6.4x |
| LZ77      | 54.62 -> 54.99 (+0.37 pp) | 658 -> 121 | 5.4x |

**Chunking trades ratio for speed on dictionary codecs**: each chunk is
compressed independently, breaking cross-chunk match/dictionary continuity.
The effect grows on small inputs — the same run on the 152 KB source tree
costs BWT +8.08 pp (21.13 -> 29.21) and LZ77 +7.03 pp, because chunk
overhead is proportionally larger. Huffman is essentially ratio-neutral.
Decompression scales similarly. For files at rest, prefer the single-threaded
default (the CLI's); reach for `--threads` when throughput matters more than
a few percent of ratio. An overlap-window fix for chunked codecs is a future
option (see ROADMAP §4 notes).

## Observations

- **Best-ratio convergence**: on text, JPEG, WAV, and the binary workload,
  BWT, Optimized, Ultra, and Extreme all land within ~0.01 pp of each other —
  the pipelines pick the same winning strategy, and Ultra/Extreme pay 2-4x
  compress time for no additional ratio on these inputs. Their value is on
  data where a non-BWT strategy occasionally wins.
- **ANS is the speed coder, not the ratio coder**: fastest compress on every
  workload (15-73 ms on megabyte-scale files) but the weakest ratio on text
  (92.60%) and it *expands* the WAV file (104.55%) — the static order-0 model
  captures neither context nor skewed audio distributions. It is a pipeline
  building block and a high-throughput option, not the files-at-rest default.
- **BWT2 (BWT -> RLE -> arithmetic) is data-dependent**: it beats plain BWT on
  WAV (91.05% vs 94.50% — RLE compresses the runs in audio BWT output) but
  loses on text (35.55% vs 26.24% — RLE after BWT hurts on text). More
  pipeline stages are not automatically better.
- **Arithmetic is the middle ground**: solid ratios (44.28% text, 91.95% WAV)
  with fast compress (344/717 ms); decompress is the slower side (388/890 ms)
  because the adaptive model updates dominate decode.
- **Text files** remain the sweet spot (26-57% depending on codec); JPEGs are
  already compressed (99.7-112%, ANS edges out on this sample); WAV audio
  compresses moderately (91-94% for the best codecs).

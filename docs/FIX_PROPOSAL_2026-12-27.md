# Fix Proposal — compressionlib review findings (2026-12-27)

Status: **FOR SIGN-OFF** — no code changed yet.
Baseline: `main` @ `4fb8a4e`, latest tag `v1.6.4` (= `bd41072`, 3 commits behind main).
Review evidence: full build (GCC 15, Release), 261/261 tests, ctest, CLI round-trip
(6,488,663 B -> 1,702,892 B, 26.24%, CRC verified), benchmark `--quick` gate,
install + consumer smoke test, hostile CLI probes. All reproduced on this machine.

Scope: fix the review findings without changing any on-disk format. No golden
fixture regeneration is required by slices 1-3 (byte-identical outputs); slice 2
adds rejections for hostile inputs only.

---

## Decisions needed before execution

### D1 — Versioning reconciliation (blocks slice 4)

The installed public API broke between `v1.6.1` (flat layout:
`compression/Lz77Compressor.hpp`, `ParallelCompressor.hpp`, ...) and `v1.6.2`
(hexagonal layout, `codec/legacy/` excluded from install). The refactor commit
message says "release 2.0.0", but it shipped inside the 1.6.x line. Per the
repo's own `docs/VERSIONING.md`, that is a MAJOR event. Two coherent ways out:

- **Option A (recommended): next release is v2.0.0.** Honest semver, matches
  VERSIONING.md as written. Requires a CHANGELOG migration section documenting
  exactly what breaks 1.6.1 -> 2.0.0 (header moves, `ParallelCompressor` ->
  `ParallelCodecDecorator`, legacy headers no longer installed) and updating
  consumer pins. Right choice if anything outside Jack's own UI repos ever
  consumed the v1.6.1 installed layout.
- **Option B: amend VERSIONING.md, release 1.7.0.** Redefine "installed public
  surface" as the facade surface (`app/`, `core/`, `codec/` registry, `format/`,
  `archive/`, `events/`) and document that the legacy codec headers were never
  part of the supported API. Pragmatic if the UI repos are the only consumers
  and already migrated — but it is a policy change after the fact, so it must
  be written down explicitly, not implied.

Either way, independent of A/B:
- CHANGELOG gains the missing `[1.6.4]` entry (3 commits: consumable-package
  options `d06b976`, release.yml fix `cba671f`, FetchContent ALIAS export
  `bd41072`). Note `1.6.3` was never tagged — record that or renumber.
- `release.yml` tag trigger narrows to `vX.Y.Z` only (it currently matches both
  `v1.0.0` and `1.0.0` styles; the repo has both, so identical versions can
  double-trigger releases).
- CMake `project(VERSION ...)` must equal the release being tagged (today:
  tag v1.6.4 ships VERSION 1.6.2).
- `examples/consumer` pin `COMPRESSIONLIB_TAG` moves to the new release tag
  (today it pins v1.6.2, two tags stale).

### D2 — Scope of this effort

- **Recommended: slices 1-4 now, slice 5 deferred** to its own sign-off.
  Slices 1-4 are fixes + docs; slice 5 is refactoring (behavior-preserving but
  touches working codec/concurrency code) and deserves its own branch and
  review per the design-first workflow.
- Alternative: include slice 5 in the same branch. Not recommended — it muddies
  revert granularity.

### D3 — GCC 15 false-positive warnings

GCC 15 emits 6 warnings on plain `std::vector` code (5x
`-Wfree-nonheap-object`, 1x `-Wstringop-overflow=`), all in
`OptimizedCompressor` reserve/push_back patterns and one test. Triaged:
ASan/UBSan job clean, all 261 tests green, code hand-verified — false positives
(known GCC 15 + libstdc++ value-range analysis issue).

- **Recommended: build-level suppression** — for GCC >= 15 add
  `-Wno-free-nonheap-object -Wno-stringop-overflow` with a comment citing the
  sanitizer evidence. Keeps source clean; suppression is visible and auditable.
- Alternatives: source-level `#pragma GCC diagnostic` around the two functions
  (scatters pragmas through otherwise clean code), or leave unsuppressed
  (warning noise on every GCC 15 build until upstream fixes it).

### D4 — Delivery shape

- **Recommended: one PR per slice** (matches repo history: PRs #24, #25 merged
  through CI), slices in order 1 -> 2 -> 3 -> 4, each slice = its own commits
  (conventional style: `fix:`, `test:`, `build:`, `docs:`), each gated by the
  slice's verification steps before the next starts.
- Alternative: single branch `fix/review-2026-12`, one PR.

---

## Slice 1 — P0 correctness fixes

Goal: no crash on hostile CLI input, no UB on crafted archives, no silent
truncation on huge inputs. All behavior-preserving for valid inputs.

### 1a. CLI argument parsing crash (confirmed: exit 134, core dump)

`app/main.cpp:71,73` call `std::stoul` inside `parseArgs`, which runs at
`main.cpp:149` — before the `try` at `:155`. Probe:
`compress_app compress default in out --threads abc` ->
`terminate called after throwing an instance of 'std::invalid_argument'`.

Fix design (testable, matches the hexagonal doctrine stated in main.cpp's own
header comment — "outermost layer: parse arguments -> dispatch"):

- Move parsing out of the executable into the library:
  new `include/compression/app/CliParser.hpp` + `src/app/CliParser.cpp`:
  `namespace compression::app { struct CliOptions {...}; CliOptions
  parseCommandLine(const std::vector<std::string> &args); }` — pure function,
  throws `core::ConfigurationError` with a message suitable for the usage
  screen on any bad input.
- `main.cpp` becomes dispatch + render only; its existing catch prints
  `Error: ...` + usage and returns 1.
- Numeric parsing via `std::from_chars` (no exceptions, no locale surprises).
- Validate: operation in {compress, decompress}; strategy resolvable via
  `CodecRegistry` (null/rle stay disabled); `--threads` integer, >= 1,
  <= `kMaxCliThreads` (proposed 1024, aligned with the decorator's
  `kMaxChunks`).
- Shared constant: promote the 1024 chunk cap to a named constant in a core
  header, used by both `CliParser` and `ParallelCodecDecorator` (today it is
  duplicated as an anonymous-namespace constant in two .cpp files).
- Library-side guard: `CompressionService::compress` rejects
  `options.threads > kMaxChunkCount` with `ConfigurationError` (today
  `--threads 100000` would spawn 100k threads and 100k futures — same class of
  bug one API layer down).

### 1b. uint32 overflow in archive bounds check (latent UB)

`src/archive/ArchiveReader.cpp:99`: `entry.firstBlock + entry.blockCount >
blockCount` — uint32 + uint32 wraps. Crafted entry with `firstBlock =
0xFFFFFFFF, blockCount = 2` passes (wrapped sum = 1), then `extract()` indexes
`blocks_[0xFFFFFFFE]` out of range.

- Fix: widen before adding: `static_cast<uint64_t>(entry.firstBlock) +
  entry.blockCount > blockCount`.
- Audited the sibling checks: line 122 (`compOffset + compLen > fileSize`,
  u64+u32 -> u64, safe) and line 221 (`offsetInFirstBlock + rawSize`,
  u32+u64 -> u64, safe). Only line 99 needs the fix.
- Test: hand-crafted minimal malicious `.cza` (header + footer + file table +
  block table written with `BinaryWriter`, ~40 LOC) asserting
  `CorruptDataError` on construct/extract. Run under ASan to prove the OOB is
  gone (ASan is exactly what catches this class).

### 1c. Silent u32 truncation compressing > 4 GiB

`src/codec/legacy/ArithmeticCompressor.cpp:31` casts `data.size()` to u32 for
the header. A 5 GiB input produces a stream that decodes to the wrong length;
CRC catches it at decompress, but compress must refuse loudly.

- Fix: named internal helper `validatedOriginalSize(size_t) -> uint32_t` that
  throws `core::ConfigurationError` above `UINT32_MAX`; used by `compress()`.
  The helper is directly unit-testable with huge values (no 4 GiB allocation
  needed).

### 1d. Archive writer truncation guards

`src/archive/ArchiveWriter.cpp:38` truncates `compressed.size()` to u32;
`options_.blockSize` is never capped. Unreachable with the default 1 MiB
block, but a caller passing `blockSize = 0xFFFFFFFF` + incompressible data
(RLE expands ~2x) silently writes a corrupt archive.

- Fix: cap `blockSize` at a named `kMaxArchiveBlockSize` (proposed 1 GiB —
  keeps worst-case ~2x expansion inside u32); check `compressed.size()` and
  `raw.size()` against `UINT32_MAX` in `writeBlock`; check `entries_.size()` /
  `blocks_.size()` against `UINT32_MAX` in `finalize`. All throw
  `ConfigurationError`.

### Slice 1 verification

- New `tests/app/CliParserTest.cpp`: hostile `--threads` (non-numeric, empty,
  `0`, `-5`, `1025`), unknown operation, unknown strategy, missing args, both
  `--threads N` and `--threads=N` forms, valid forms.
- Malicious-archive test (1b) under ASan/UBSan.
- `validatedOriginalSize` unit tests (1c); blockSize-cap tests (1d).
- Re-run the original crash probe: expect exit 1 + usage, no core.
- Full `ctest` green; CLI round-trip on `data/test.txt` byte-identical result
  (ratio 26.24%, CRC 0x2c4d96e7); golden tests unchanged.
- Commits: one per fix (1a, 1b, 1c, 1d). Effort: ~0.5 day.

---

## Slice 2 — .cza hostile-input coverage + memory-amplification fix

The fuzz gates cover registry codecs and CPRO framing, but not the `.cza`
archive format at all — the one format with the most metadata fields.

### 2a. Archive mutation fuzz gate

- New `tests/security/ArchiveFuzzGateTest.cpp` in the established style
  (deterministic `SeededRng`, corpus-driven, "only runtime_error-family
  exceptions" contract).
- Extract `SeededRng` from `FuzzGatesTest.cpp` into a shared test header
  (e.g. `tests/test_support/SeededRng.hpp`) — both files use it; duplication
  violates the repo's own DRY rule.
- Mutations: byte flips, truncations, junk appends, and targeted corruptions
  of every header/table field (blockSize, codec id, entry count, block count,
  firstBlock, blockCount, compOffset, compLen, rawLen, name length).
- Operations exercised: `list()`, `extract()` for every entry, `verify()`.
  Contract: throws `CompressionError`-family or succeeds; never crashes, never
  hangs, never non-runtime exceptions.

### 2b. Memory-amplification hardening (found while designing slice 1 fixes)

`ArchiveReader::extract()` materializes every compressed block of an entry
before decompressing (`ArchiveReader.cpp:199-202`), and `verify()`
materializes all blocks (`:237-240`). Per-block `compLen <= fileSize` is
validated, but block records may alias each other in a crafted archive, so
the sum is unbounded: a ~1 MB crafted file can claim 2^20 blocks all pointing
at the same region -> attempted allocation up to ~2^20 x fileSize (terabytes).

- Fix for `extract()`: decompress block-by-block appending directly into the
  output (drops the intermediate compressed copy entirely — strictly less
  memory than today for valid archives too). Parallelism note: reads are
  already sequential (source not thread-safe); keep per-block decompression
  sequential here, or bound in-flight work — design detail, both acceptable.
- Fix for `verify()`: pre-compute the sum of `compLen` over the block table
  and reject above a named cap (proposed 4 GiB, documented as tunable) before
  materializing; keep parallel decompression within the cap.
- Legitimate archives are far below both caps (entry blocks are near-disjoint;
  sum ~= rawSize), so no valid input is affected.

### Slice 2 verification

- Fuzz gate green in the normal suite AND under the ASan/UBSan CI job.
- Hang bound: every mutation path completes in the existing suite runtime
  (today's suite: 3.2 s; budget +5 s).
- Memory-amplification test: crafted aliasing archive rejected by the cap
  before allocation (assert the throw, under ASan).
- Commits: 2a, 2b separately. Effort: ~0.5-1 day.

---

## Slice 3 — Build hygiene: warnings on, dead code off

The repo enables **zero** compiler warning flags (no `-Wall`/`-Wextra`/`-Werror`
in any CMakeLists), which is how 5 dead functions shipped in
`HuffmanCompressor.cpp` — and why real warnings would pass silently forever.
Its own CODE_REVIEW_CHECKLIST.md §5 ("No dead code") is currently violated.

### 3a. Enable warnings

- `-Wall -Wextra` for GCC/Clang, `/W4` for MSVC, on library + tests + app
  targets (small CMake helper or per-target option).
- No `-Werror` in this slice (a new compiler shouldn't break builds); propose
  enabling it CI-only in a follow-up once the tree is clean on all three
  release compilers.

### 3b. Remove dead code

Delete the 5 compiler-confirmed-unused static functions in
`HuffmanCompressor.cpp`: `bitsRequired` (:128), `byteToBitString` (:122),
`getNodeDesc` (:140), `serializeUint64` (:99), `deserializeUint64` (:106).
All internal (static / anonymous namespace); outputs are byte-identical by
construction — golden tests + full suite prove it.

### 3c. Fix everything -Wall -Wextra surfaces

Unknown count until enabled (expected: sign-compare / unused-parameter in
legacy codecs). Budget: fix all in this slice; if the cleanup exceeds ~50
sites, split the remainder into its own sub-slice rather than suppressing.

### 3d. GCC 15 false positives (per D3)

Build-level `-Wno-free-nonheap-object -Wno-stringop-overflow` for GCC >= 15
with an explanatory comment referencing the ASan-clean triage.

### 3e. Small cleanups

- Drop unused `#include <iostream>` from `ArithmeticCompressor.cpp`.
- Replace the stream-of-consciousness comment in `AdaptiveContextModel::
  rescale()` ("WE NEED TO STORE COUNTS SEPARATELY...") with a proper doc
  comment explaining the halving/rebuild strategy.
- Remove the `(void)start;` hack in `ArchiveService::create` (either use the
  timer or delete the variable).
- Deferred (listed, not done): `std::byte` -> `uint8_t` migration in
  HuffmanCompressor internals (zero functional gain, churns working codec
  code); `ThreadPool::enqueue` duplicates `IExecutor::submit` (used only by
  its own test — consolidate in slice 5).

### Slice 3 verification

- Zero warnings under `-Wall -Wextra` on GCC and Clang locally.
- Full suite green, including under ASan/UBSan.
- Golden tests prove byte-identical formats.
- Benchmark `--quick` gate green; ratios unchanged for existing strategies
  (checklist §6).
- Commits: 3a, 3b, 3c(+3d), 3e. Effort: ~0.5 day + unknown cleanup pass.

---

## Slice 4 — Docs, benchmarks, versioning coherence (after D1)

### 4a. CHANGELOG

- Add the missing `[1.6.4]` entry (the 3 commits listed under D1).
- Add `[Unreleased]` (or the new version per D1) covering slices 1-3.
- If D1 = Option A: add the 1.6.1 -> 2.0.0 migration section documenting the
  installed-API break (header moves, removed `ParallelCompressor`, legacy
  exclusion) — VERSIONING.md requires exactly this for MAJOR bumps.

### 4b. Version + tags + pin

- CMake `project(VERSION ...)` set to the release version (D1).
- `release.yml` trigger narrowed to `vX.Y.Z`.
- `examples/consumer` `COMPRESSIONLIB_TAG` default -> new tag.

### 4c. README (currently stale in 5+ ways)

- Badges + clone URL: `jtrefon/compressor` -> `jtrefon/compressionlib`
  (today they name a different repo).
- Usage example: the current one includes `<compression/Lz77Compressor.hpp>`,
  which (a) moved to `codec/legacy/` and (b) is excluded from the install —
  it can never compile for a consumer. Replace with the facade-based example
  proven by `examples/consumer/main.cpp` (CompressionService + registry +
  archive), verified by actually building it against an installed package.
- Strategy list: add `ans`, `bwt2`; note null/rle are registry-only (not
  CLI-selectable); document the `--threads` cap.
- Test categories: replace the stale 8-suite enumeration with "run ctest".
- CMake requirement 3.14+ -> 3.15+ (what `cmake_minimum_required` says).
- Add a short `.cza` archive section (ArchiveService is shipped and tested but
  entirely undocumented in the README).

### 4d. CONTRIBUTING.md

Same repo-name and CMake-version fixes; clone URL.

### 4e. ROADMAP.md

- ANS: "not started" -> done (shipped; CHANGELOG 1.6.2 + golden tests).
- Update the "Current state" section (it predates the hexagonal refactor and
  omits bwt2/ans pipelines).

### 4f. BENCHMARKS.md

- Regenerate with real runs covering `ans`, `bwt2`, `ultra`, `extreme` — the
  current release's headline codecs have no published numbers.
- Document the multithreaded BWT ratio regression (text: 26.86% single-thread
  vs 29.56% 10-thread — chunking breaks dictionary continuity) with a note
  that an overlap-window fix is a future option (out of scope here).

### 4g. NOTICE / data asset attribution

`data/` ships third-party assets with no attribution: Project Gutenberg text
(Sherlock Holmes), a Freesound WAV (silverillusionist, "ascendancy-music-
sample"), an Unsplash JPG (Faizur Rehman). At execution: verify each license;
add attributions to NOTICE; **replace any asset whose license is incompatible
with Apache-2.0 redistribution** (benchmark works with any file — e.g.
CC0-generated substitutes).

### Slice 4 verification

- README example compiles against an installed package (build it, don't just
  read it).
- Strategy lists in docs == `CodecRegistry::all()` output (cross-checked
  programmatically).
- CHANGELOG entries match `git log` per tag.
- Tag/CMake/CHANGELOG/pin all agree.
- Commits: 4a-4g grouped logically (docs vs versioning). Effort: ~0.5 day
  + benchmark runtime.

---

## Slice 5 — DEFERRED: architecture-proposal debt (separate sign-off)

Remaining violations of `docs/architecture-proposal-2.0.md` and the repo's own
checklist §3. Behavior-preserving refactors; own branch/PR.

- 5a. `ExtremeCompressor`: replace 5 raw `std::async` threads per compress()
  call with the injected `IExecutor` (proposal violation #6; today
  untestable/non-injectable and oversubscribes under concurrent use). Output
  must stay byte-identical (strategy order + min_element tie-breaks preserved;
  regression tests cover).
- 5b. `Lz77Compressor`: options struct replacing three positional bools
  (violation #10 — `(32768, 3, 258, false, true, true)` call sites in
  registry, Extreme, Ultra, Optimized, tests).
- 5c. `mutable` cleanup (violation #7): decorators' `inner_` (mutable not
  needed), `UltraCompressor` children (investigate lazy-init; prefer ctor
  construction), `TimedCodec::lastElapsed_` (real data race if shared —
  mutex or non-const API + doc; README's "thread-safe for concurrent use"
  claim must be made true or narrowed).
- 5d. `EventBus`: snapshot listeners under lock, invoke outside the lock —
  today a listener that subscribes/unsubscribes inside a callback self-deadlocks
  (non-recursive mutex held across `onEvent`). Add the deadlock regression test.
- 5e. `ThreadPool` ctor: if worker-thread creation throws mid-loop, destroying
  joinable threads calls `std::terminate` — wrap and shut down cleanly.
- 5f. Consolidate `ThreadPool::enqueue` into `IExecutor::submit`.

Effort: 1-2 days.

---

## Explicitly out of scope

- Stored-fallback for small/incompressible files (73 B -> 92 B today): format
  change, needs its own design.
- Multithreaded BWT ratio fix (overlap windows): format-adjacent change.
- libFuzzer/AFL integration: deterministic seeded gates are the right CI choice;
  documented as such.
- ROADMAP algorithm items (PPM, PAQ, LZMA, BCJ, neural).
- `std::byte` migration (deferred, see 3e).

## Whole-effort acceptance criteria

1. Zero-warning builds under `-Wall -Wextra` (GCC + Clang); suite green under
   ASan/UBSan.
2. Hostile CLI probes (bad `--threads`, unknown ops/strategies, missing args)
   exit 1 with usage — no core dumps.
3. Crafted-hostile `.cza` suite throws `CorruptDataError`-family under ASan;
   no unbounded allocations.
4. Docs match reality: README example compiles against the installed package;
   CHANGELOG covers every tag; ROADMAP current; NOTICE attributes data assets.
5. Tag / CMake VERSION / CHANGELOG / consumer pin all agree; one tag style
   going forward.
6. All new code test-covered; benchmark ratios unchanged for existing
   strategies; zero `DISABLED_` tests (checklist §4/§6).

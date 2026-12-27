// Deterministic mutation fuzz gate for the .cza archive format — the one
// shipped format the codec fuzz gate (FuzzGatesTest.cpp) did not cover, and
// the one with the most metadata fields (footer, file table, block table).
//
// Contract (same as the codec gate): a mutated archive may only surface as
// std::runtime_error — the documented error contract, since every library
// error derives from it. Anything else (crash, hang, non-runtime exception)
// is a bug. Seeded and deterministic so failures reproduce exactly in CI.

#include <compression/archive/ArchiveReader.hpp>
#include <compression/archive/ArchiveWriter.hpp>
#include <compression/core/Errors.hpp>

#include "test_support/SeededRng.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <exception>
#include <string>
#include <vector>

using namespace compression;
using namespace compression::archive;

namespace {

// Builds a small multi-block archive in memory: two small entries plus one
// entry spanning several blocks, so mutations hit the file table, the block
// table, and block payloads. blockSize=256 keeps the file tiny (fast fuzz,
// tight bounds on any accepted work).
std::vector<uint8_t> buildFuzzArchive() {
  ArchiveBuildOptions options;
  options.blockSize = 256;
  core::MemoryByteSink sink;
  ArchiveWriter writer(sink, options);

  std::vector<uint8_t> a(600);
  for (std::size_t i = 0; i < a.size(); ++i) {
    a[i] = static_cast<uint8_t>(i % 251);
  }
  const std::vector<uint8_t> b(100, 'x');
  std::vector<uint8_t> c(2000);
  for (std::size_t i = 0; i < c.size(); ++i) {
    c[i] = static_cast<uint8_t>((i * 7) % 253);
  }

  writer.addEntry("a.txt", core::ByteView(a));
  writer.addEntry("b.bin", core::ByteView(b));
  writer.addEntry("sub/c.dat", core::ByteView(c));
  writer.finalize();
  return sink.take();
}

// Corrupted input may only surface as std::runtime_error (the documented
// contract — all library errors derive from it). Anything else is a bug.
void expectOnlyRuntimeErrors(const std::vector<uint8_t> &mutated,
                             const std::string &context) {
  try {
    core::MemoryByteSource source(mutated);
    ArchiveReader reader(source);
    // Bound the entry loop defensively: a hostile footer could claim a large
    // entry count; the fuzz corpus can never legitimately reach it, but the
    // gate must not be the thing that turns a parse into a long loop.
    const std::uint32_t entryCount =
        std::min<std::uint32_t>(static_cast<std::uint32_t>(
                                    reader.listing().entries.size()),
                                16u);
    for (EntryId id = 0; id < entryCount; ++id) {
      core::MemoryByteSink out;
      reader.extract(id, out);
    }
    (void)reader.verify();
  } catch (const std::runtime_error &) {
    // Expected rejection of corrupted input.
  } catch (const std::exception &e) {
    FAIL() << context << ": non-runtime_error exception on corrupted input: "
           << e.what();
  } catch (...) {
    FAIL() << context << ": unknown exception type on corrupted input";
  }
}

// --- Footer/table layout helpers (for the targeted invariant tests) ---

struct ArchiveLayout {
  std::uint64_t fileTableOffset = 0;
  std::uint64_t blockTableOffset = 0;
  std::uint32_t entryCount = 0;
  std::uint32_t blockCount = 0;
};

// Footer layout (28 bytes at end of file): u64 fileTableOffset,
// u64 blockTableOffset, u32 entryCount, u32 blockCount, u32 magic.
ArchiveLayout readLayout(const std::vector<uint8_t> &bytes) {
  ArchiveLayout layout;
  const std::size_t base = bytes.size() - 28;
  auto readU64 = [&](std::size_t pos) {
    std::uint64_t value = 0;
    for (int i = 7; i >= 0; --i) {
      value = (value << 8) | bytes[pos + static_cast<std::size_t>(i)];
    }
    return value;
  };
  auto readU32 = [&](std::size_t pos) {
    return static_cast<std::uint32_t>(bytes[pos]) |
           (static_cast<std::uint32_t>(bytes[pos + 1]) << 8) |
           (static_cast<std::uint32_t>(bytes[pos + 2]) << 16) |
           (static_cast<std::uint32_t>(bytes[pos + 3]) << 24);
  };
  layout.fileTableOffset = readU64(base);
  layout.blockTableOffset = readU64(base + 8);
  layout.entryCount = readU32(base + 16);
  layout.blockCount = readU32(base + 20);
  return layout;
}

void writeU32At(std::vector<uint8_t> &bytes, std::size_t pos,
                std::uint32_t value) {
  bytes[pos] = static_cast<uint8_t>(value);
  bytes[pos + 1] = static_cast<uint8_t>(value >> 8);
  bytes[pos + 2] = static_cast<uint8_t>(value >> 16);
  bytes[pos + 3] = static_cast<uint8_t>(value >> 24);
}

void writeU64At(std::vector<uint8_t> &bytes, std::size_t pos,
                std::uint64_t value) {
  for (int i = 0; i < 8; ++i) {
    bytes[pos + static_cast<std::size_t>(i)] =
        static_cast<uint8_t>(value >> (8 * i));
  }
}

// Block record layout (21 bytes): u8 codec, u64 compOffset, u32 compLen,
// u32 rawLen, u32 checksum.
std::size_t blockRecordOffset(std::size_t tableOffset, std::uint32_t index) {
  return tableOffset + 4 + static_cast<std::size_t>(index) * 21;
}

} // namespace

TEST(ArchiveFuzzGateTest, MutatedArchivesOnlySurfaceRuntimeErrors) {
  const std::vector<uint8_t> archive = buildFuzzArchive();
  ASSERT_GT(archive.size(), 100u);

  // Sanity: the unmutated archive lists, extracts, and verifies cleanly.
  {
    core::MemoryByteSource source(archive);
    ArchiveReader reader(source);
    ASSERT_EQ(reader.listing().entries.size(), 3u);
    for (EntryId id = 0; id < 3; ++id) {
      core::MemoryByteSink out;
      ASSERT_NO_THROW(reader.extract(id, out));
    }
    const auto results = reader.verify();
    ASSERT_EQ(results.size(), reader.listing().blockCount);
    for (const auto &result : results) {
      ASSERT_TRUE(result.ok) << "block " << result.blockIndex;
    }
  }

  test_support::SeededRng rng(0x4C7A17U + 977u);
  for (int iter = 0; iter < 300; ++iter) {
    std::vector<uint8_t> mutated = archive;
    switch (rng.below(6)) {
    case 0: // flip one byte anywhere
      if (!mutated.empty()) {
        mutated[rng.below(mutated.size())] ^=
            static_cast<uint8_t>(1u << rng.below(8));
      }
      break;
    case 1: // truncate
      if (!mutated.empty()) {
        mutated.resize(rng.below(mutated.size() + 1));
      }
      break;
    case 2: // append junk
      for (std::size_t n = rng.below(16); n > 0; --n) {
        mutated.push_back(rng.byte());
      }
      break;
    case 3: // replace with a small random buffer
      mutated.clear();
      for (std::size_t n = rng.below(64); n > 0; --n) {
        mutated.push_back(rng.byte());
      }
      break;
    case 4: { // corrupt the 12-byte container header
      const std::size_t pos = rng.below(12);
      if (pos < mutated.size()) {
        mutated[pos] ^= static_cast<uint8_t>(1u << rng.below(8));
      }
      break;
    }
    default: { // corrupt the tail region (block table + footer)
      const std::size_t pos = mutated.size() - 1 - rng.below(60);
      if (pos < mutated.size()) {
        mutated[pos] ^= static_cast<uint8_t>(1u << rng.below(8));
      }
      break;
    }
    }
    expectOnlyRuntimeErrors(mutated, "iteration " + std::to_string(iter));
  }
}

// Writer-produced archives tile block data disjointly, so the sum of
// compLen over the block table never exceeds the file size. Point every
// block at the same offset with an inflated length: each record passes the
// per-block range check, but the aggregate must be rejected by verify()
// before any read buffer is allocated.
TEST(ArchiveFuzzGateTest, OverlappingBlockRecordsRejectedByVerify) {
  std::vector<uint8_t> bytes = buildFuzzArchive();
  const ArchiveLayout layout = readLayout(bytes);
  ASSERT_GE(layout.blockCount, 3u) << "fuzz archive needs several blocks";

  const std::uint32_t inflatedLen =
      static_cast<std::uint32_t>(bytes.size() / 2);
  for (std::uint32_t i = 0; i < layout.blockCount; ++i) {
    const std::size_t record = blockRecordOffset(layout.blockTableOffset, i);
    writeU64At(bytes, record + 1, 12);        // all blocks alias one region
    writeU32At(bytes, record + 9, inflatedLen); // compLen
  }

  core::MemoryByteSource source(bytes);
  ArchiveReader reader(source); // per-block checks pass; construct must not throw
  EXPECT_THROW(reader.verify(), core::CorruptDataError);
}

// An entry's blocks account for at most its own bytes plus shared boundary
// blocks. Inflate every block's rawLen: extract() must reject the entry
// before reading or decompressing anything.
TEST(ArchiveFuzzGateTest, InflatedEntryRawSizesRejectedByExtract) {
  std::vector<uint8_t> bytes = buildFuzzArchive();
  const ArchiveLayout layout = readLayout(bytes);
  ASSERT_GE(layout.blockCount, 1u);

  for (std::uint32_t i = 0; i < layout.blockCount; ++i) {
    writeU32At(bytes, blockRecordOffset(layout.blockTableOffset, i) + 13,
               0x30000000u); // rawLen = 768 MiB per block
  }

  core::MemoryByteSource source(bytes);
  ArchiveReader reader(source);
  core::MemoryByteSink out;
  EXPECT_THROW(reader.extract(0, out), core::CorruptDataError);
}

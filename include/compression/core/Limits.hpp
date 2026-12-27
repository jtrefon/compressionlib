#pragma once

#include <cstddef>

namespace compression {
namespace core {

/**
 * @brief Upper bound on parallel chunk/thread counts.
 *
 * Applied to caller-supplied concurrency (CLI --threads,
 * CompressionOptions::threads, ParallelCodecDecorator chunkCount) so a bad or
 * hostile configuration cannot size thread pools and futures vectors without
 * bound. Chunk counts read from on-disk frame headers are validated against
 * the same limit, so a file and its in-memory configuration agree.
 */
inline constexpr std::size_t kMaxChunkCount = 1024;

} // namespace core
} // namespace compression

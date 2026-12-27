#pragma once

#include <compression/FileFormat.hpp>

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace compression {
namespace app {

/**
 * @brief Parsed command-line arguments (value object).
 *
 * Produced by parseCommandLine(); carries only what the syntax layer can
 * validate. Strategy names are resolved to codec ids separately via
 * resolveCliStrategy() so the parse step stays free of registry policy.
 */
struct CliOptions {
  std::string operation; ///< "compress" or "decompress"
  std::string strategy;  ///< strategy name as given (ignored on decompress)
  std::filesystem::path input;
  std::filesystem::path output;
  std::size_t threads = 1; ///< 1 = single-threaded (best ratio) by default
};

/**
 * @brief Whether a codec may be selected as a CLI strategy.
 *
 * Single source of truth for the policy: Null and RLE are reference/test
 * codecs, not user strategies. The usage screen and resolveCliStrategy()
 * both consult this, so they can never disagree.
 */
bool isStrategyCliSelectable(format::AlgorithmID id);

/**
 * @brief Parses command-line arguments (program name excluded).
 *
 * Usage: <compress|decompress> <strategy|ignored_on_decompress> <input_file>
 * <output_file> [--threads N | --threads=N | --no-threads]
 *
 * @throws core::ConfigurationError with a user-displayable message on any
 * invalid input: wrong argument count, unknown operation, missing or
 * non-numeric --threads value, out-of-range thread count (1..core::kMaxChunkCount),
 * unknown options, or trailing arguments.
 */
CliOptions parseCommandLine(const std::vector<std::string> &args);

/**
 * @brief Maps a CLI strategy name to its codec id.
 *
 * "default" selects the Optimized codec. Unknown names and codecs that are
 * not CLI-selectable (see isStrategyCliSelectable) are rejected.
 *
 * @throws core::ConfigurationError on unknown or disabled strategies.
 */
format::AlgorithmID resolveCliStrategy(const std::string &name);

} // namespace app
} // namespace compression

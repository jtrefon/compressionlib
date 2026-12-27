#include <compression/app/CliParser.hpp>

#include <compression/codec/CodecRegistry.hpp>
#include <compression/core/Errors.hpp>
#include <compression/core/Limits.hpp>

#include <charconv>
#include <system_error>

namespace compression {
namespace app {

namespace {

// Parses a --threads value strictly: digits only, no sign, no trailing
// characters, no overflow. std::from_chars reports all of these without
// throwing (std::stoul did, and an uncaught throw terminated the CLI).
std::size_t parseThreadCount(const std::string &text) {
  std::size_t value = 0;
  const char *const begin = text.c_str();
  const char *const end = begin + text.size();
  const std::from_chars_result result = std::from_chars(begin, end, value);
  if (result.ec != std::errc{} || result.ptr != end) {
    throw core::ConfigurationError("Invalid --threads value: '" + text +
                                   "' (expected an integer)");
  }
  if (value == 0 || value > core::kMaxChunkCount) {
    throw core::ConfigurationError("--threads must be between 1 and " +
                                   std::to_string(core::kMaxChunkCount) +
                                   ", got " + std::to_string(value));
  }
  return value;
}

} // namespace

bool isStrategyCliSelectable(format::AlgorithmID id) {
  // Null and RLE are reference/test codecs, not user strategies.
  return id != format::AlgorithmID::NULL_COMPRESSOR &&
         id != format::AlgorithmID::RLE_COMPRESSOR;
}

CliOptions parseCommandLine(const std::vector<std::string> &args) {
  if (args.size() < 4) {
    throw core::ConfigurationError(
        "Expected: <compress|decompress> <strategy> <input_file> "
        "<output_file> [--threads N|--no-threads]");
  }

  CliOptions cli;
  cli.operation = args[0];
  cli.strategy = args[1];
  cli.input = args[2];
  cli.output = args[3];

  if (cli.operation != "compress" && cli.operation != "decompress") {
    throw core::ConfigurationError("Unknown operation: '" + cli.operation +
                                   "' (expected 'compress' or 'decompress')");
  }

  for (std::size_t i = 4; i < args.size(); ++i) {
    const std::string &arg = args[i];
    if (arg == "--no-threads") {
      cli.threads = 1;
    } else if (arg == "--threads") {
      if (i + 1 >= args.size()) {
        throw core::ConfigurationError("--threads requires a value");
      }
      cli.threads = parseThreadCount(args[++i]);
    } else if (arg.rfind("--threads=", 0) == 0) {
      cli.threads = parseThreadCount(arg.substr(std::string("--threads=").size()));
    } else {
      throw core::ConfigurationError("Unknown option: '" + arg + "'");
    }
  }
  return cli;
}

format::AlgorithmID resolveCliStrategy(const std::string &name) {
  if (name == "default") {
    return format::AlgorithmID::OPTIMIZED_COMPRESSOR;
  }
  const codec::CodecRegistry &registry = codec::CodecRegistry::instance();
  if (!registry.contains(name)) {
    throw core::ConfigurationError("Unknown compression strategy: '" + name +
                                   "'");
  }
  const format::AlgorithmID id = registry.idOf(name);
  if (!isStrategyCliSelectable(id)) {
    throw core::ConfigurationError("Strategy is not selectable from the CLI: '" +
                                   name + "'");
  }
  return id;
}

} // namespace app
} // namespace compression

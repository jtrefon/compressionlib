// app/main.cpp — CLI adapter for CompressionService.
//
// This is the outermost layer: parse arguments -> dispatch to the facade ->
// render results. It contains no compression, framing, or I/O logic — all of
// that lives in the library. Argument parsing and validation live in
// app::parseCommandLine (library code, unit-tested in tests/app/); strategy
// names are resolved through app::resolveCliStrategy, and the strategy list
// in the usage screen comes from the CodecRegistry via the same selectability
// policy the parser enforces.

#include <compression/app/CliParser.hpp>
#include <compression/app/CompressionService.hpp>
#include <compression/codec/CodecRegistry.hpp>
#include <compression/core/Errors.hpp>
#include <compression/core/Limits.hpp>

#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace compression;

namespace {

void printUsage(const char *appName) {
  std::cerr << "Usage: " << appName
            << " <compress|decompress> <strategy|ignored_on_decompress> "
               "<input_file> <output_file> [--threads N|--no-threads]\n"
            << "  threads: 1.." << core::kMaxChunkCount
            << " (default 1 = single-threaded, best ratio)\n"
            << "Strategies: default(optimized), ";
  bool first = true;
  for (const auto &[id, name] : codec::CodecRegistry::instance().all()) {
    if (!app::isStrategyCliSelectable(id)) {
      continue;
    }
    if (!first) {
      std::cerr << ", ";
    }
    first = false;
    std::cerr << name;
  }
  std::cerr << "\n";
}

// Event sink: renders progress events from the facade to the console.
class ProgressPrinter final : public events::IEventListener {
public:
  void onEvent(const events::CompressionEvent &event) override {
    switch (event.type) {
    case events::EventType::OperationStarted:
      std::cout << "  Progress: 0%" << std::flush;
      break;
    case events::EventType::ChunkProgress:
      std::cout << "\r  Progress: " << static_cast<int>(event.progressPct)
                << "%" << std::flush;
      break;
    case events::EventType::OperationCompleted:
      std::cout << "\r  Progress: " << static_cast<int>(event.progressPct)
                << "%" << std::endl;
      break;
    default:
      break;
    }
  }
};

void printCompressSummary(const CompressResult &result) {
  std::cout << "  input  : " << result.inBytes << " bytes\n"
            << "  output : " << result.outBytes << " bytes (ratio "
            << std::fixed << std::setprecision(2) << (result.ratio * 100.0)
            << "%)\n"
            << "  crc32  : 0x" << std::hex << std::setw(8) << std::setfill('0')
            << result.crc << std::dec << std::setfill(' ') << "\n"
            << "  elapsed: " << result.elapsed.count() << " ms\n";
}

void printExtractSummary(const ExtractResult &result) {
  std::cout << "  input  : " << result.inBytes << " bytes\n"
            << "  output : " << result.outBytes << " bytes\n"
            << "  crc32  : 0x" << std::hex << std::setw(8) << std::setfill('0')
            << result.crc << std::dec << std::setfill(' ') << " (verified)\n"
            << "  elapsed: " << result.elapsed.count() << " ms\n";
}

} // namespace

int main(int argc, char *argv[]) {
  const std::vector<std::string> args(argv + 1, argv + argc);

  // Parse errors are usage errors: report and show the usage screen.
  app::CliOptions cli;
  try {
    cli = app::parseCommandLine(args);
  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << "\n";
    printUsage(argv[0]);
    return 1;
  }

  try {
    auto bus = std::make_shared<events::EventBus>();
    auto progress = std::make_shared<ProgressPrinter>();
    bus->subscribe(progress);
    CompressionService service(bus);

    if (cli.operation == "compress") {
      CompressionOptions options;
      options.codec = app::resolveCliStrategy(cli.strategy);
      options.threads = cli.threads;

      std::cout << "Compressing " << cli.input.string() << " -> "
                << cli.output.string() << " [" << cli.strategy << "]\n";
      const CompressResult result =
          service.compressFile(cli.input, cli.output, options);
      printCompressSummary(result);
    } else {
      std::cout << "Decompressing " << cli.input.string() << " -> "
                << cli.output.string() << "\n";
      const ExtractResult result =
          service.decompressFile(cli.input, cli.output);
      printExtractSummary(result);
    }

    std::cout << cli.operation << " completed successfully." << std::endl;
    return 0;
  } catch (const core::ConfigurationError &e) {
    // Bad configuration (e.g. unknown strategy): report and show usage.
    std::cerr << "Error: " << e.what() << "\n";
    printUsage(argv[0]);
    return 1;
  } catch (const std::exception &e) {
    std::cerr << "Error: " << e.what() << std::endl;
    return 1;
  }
}

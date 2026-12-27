#include <compression/app/CliParser.hpp>

#include <compression/codec/CodecRegistry.hpp>
#include <compression/core/Errors.hpp>

#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace compression;

namespace {

std::vector<std::string> args(std::initializer_list<const char *> items) {
  std::vector<std::string> result;
  result.reserve(items.size());
  for (const char *item : items) {
    result.emplace_back(item);
  }
  return result;
}

} // namespace

TEST(CliParserTest, MinimalCompressArguments) {
  const app::CliOptions cli = app::parseCommandLine(
      args({"compress", "default", "in.txt", "out.cpro"}));
  EXPECT_EQ(cli.operation, "compress");
  EXPECT_EQ(cli.strategy, "default");
  EXPECT_EQ(cli.input, "in.txt");
  EXPECT_EQ(cli.output, "out.cpro");
  EXPECT_EQ(cli.threads, 1u); // default: single-threaded, best ratio
}

TEST(CliParserTest, DecompressAcceptsAnyStrategyArgument) {
  // The strategy argument is ignored on decompress (documented CLI behavior).
  const app::CliOptions cli = app::parseCommandLine(
      args({"decompress", "ignored", "in.cpro", "out.txt"}));
  EXPECT_EQ(cli.operation, "decompress");
  EXPECT_EQ(cli.strategy, "ignored");
}

TEST(CliParserTest, ThreadsFlagForms) {
  EXPECT_EQ(app::parseCommandLine(
                args({"compress", "lz77", "i", "o", "--threads", "4"}))
                .threads,
            4u);
  EXPECT_EQ(app::parseCommandLine(
                args({"compress", "lz77", "i", "o", "--threads=4"}))
                .threads,
            4u);
  EXPECT_EQ(app::parseCommandLine(
                args({"compress", "lz77", "i", "o", "--no-threads"}))
                .threads,
            1u);
  EXPECT_EQ(app::parseCommandLine(
                args({"compress", "lz77", "i", "o", "--threads", "1024"}))
                .threads,
            1024u);
}

TEST(CliParserTest, TooFewArgumentsRejected) {
  EXPECT_THROW(app::parseCommandLine(args({})), core::ConfigurationError);
  EXPECT_THROW(app::parseCommandLine(args({"compress", "default", "in.txt"})),
               core::ConfigurationError);
}

TEST(CliParserTest, UnknownOperationRejected) {
  EXPECT_THROW(app::parseCommandLine(args({"frobnicate", "default", "i", "o"})),
               core::ConfigurationError);
}

TEST(CliParserTest, HostileThreadsValuesRejected) {
  // Each of these used to crash the CLI with std::terminate (uncaught
  // std::invalid_argument from std::stoul, thrown outside the try block).
  for (const char *bad :
       {"abc", "", "0", "-5", "1025", "99999999999999999999", "4x", " 4"}) {
    EXPECT_THROW(
        app::parseCommandLine(
            args({"compress", "lz77", "i", "o", "--threads", bad})),
        core::ConfigurationError)
        << "threads='" << bad << "'";
  }
  // --threads with no value at the end of the argument list.
  EXPECT_THROW(app::parseCommandLine(
                   args({"compress", "lz77", "i", "o", "--threads"})),
               core::ConfigurationError);
}

TEST(CliParserTest, UnknownOptionAndTrailingArgumentsRejected) {
  EXPECT_THROW(app::parseCommandLine(
                   args({"compress", "lz77", "i", "o", "--bogus"})),
               core::ConfigurationError);
  EXPECT_THROW(app::parseCommandLine(
                   args({"compress", "lz77", "i", "o", "extra"})),
               core::ConfigurationError);
}

TEST(CliParserTest, StrategyResolution) {
  EXPECT_EQ(app::resolveCliStrategy("default"),
            format::AlgorithmID::OPTIMIZED_COMPRESSOR);
  EXPECT_EQ(app::resolveCliStrategy("lz77"),
            format::AlgorithmID::LZ77_COMPRESSOR);
  EXPECT_EQ(app::resolveCliStrategy("ans"),
            format::AlgorithmID::ANS_COMPRESSOR);
  EXPECT_EQ(app::resolveCliStrategy("bwt2"),
            format::AlgorithmID::PIPELINE_BWT_COMPRESSOR);
}

TEST(CliParserTest, UnknownAndDisabledStrategiesRejected) {
  EXPECT_THROW(app::resolveCliStrategy("nope"), core::ConfigurationError);
  // Null and RLE are reference/test codecs, not user strategies.
  EXPECT_THROW(app::resolveCliStrategy("null"), core::ConfigurationError);
  EXPECT_THROW(app::resolveCliStrategy("rle"), core::ConfigurationError);
}

TEST(CliParserTest, SelectablePolicyMatchesRegistry) {
  // The usage screen and the parser must agree on what is selectable, and
  // every selectable registry name must resolve.
  for (const auto &[id, name] : codec::CodecRegistry::instance().all()) {
    const bool selectable = app::isStrategyCliSelectable(id);
    EXPECT_EQ(selectable, name != "null" && name != "rle") << name;
    if (selectable) {
      EXPECT_NO_THROW(app::resolveCliStrategy(name));
    } else {
      EXPECT_THROW(app::resolveCliStrategy(name), core::ConfigurationError);
    }
  }
}

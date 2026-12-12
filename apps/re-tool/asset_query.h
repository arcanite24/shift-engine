#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace re_tool {

struct Options {
  std::string_view command;
  std::filesystem::path source, update, output;
  std::string path, member, expect_layer;
  size_t limit = 0;
  size_t hex = 0;
  bool json = false;
  bool gauges = false;
  bool raw_member = false;
  std::string_view inspect;
};

Options parse_options(int argc, char** argv);
void run_query(const Options& options);

}  // namespace re_tool

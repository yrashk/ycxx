module ycxx.pipeline;

import std;

namespace ycxx::pipeline {

Message unreadable_source_diagnostic(std::string_view path) {
  return {.offset = std::nullopt, .text = std::format("cannot read '{}'", path),
          .where = "ycxx", .code = "driver.unreadable_source"};
}

}  // namespace ycxx::pipeline

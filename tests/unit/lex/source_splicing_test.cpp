import std;
import ycxx.lex;
import ycxx.unit;

using ycxx::lex::LineSplicing;
using ycxx::lex::Source;
using ycxx::unit::check;

namespace {
void check_source(LineSplicing mode, bool snapshot) {
  const std::string line = "x\\ \t\r\ny\\\nz\\\r\nw\n";
  const std::string padding = snapshot ? "// " + std::string(5000, 'a') + "\n" : "";
  const std::string physical = padding + line;
  std::vector<ycxx::lex::LexDiagnostic> diags;
  const Source source(physical, diags, snapshot, mode);
  const std::string_view expected = mode == LineSplicing::adjacent ? "x\\ \t\nyzw\n" : "xyzw\n";
  check(diags.empty(), "well-formed UTF-8");
  check(source.text() == padding + std::string(expected), "logical text agrees with the selected splice rule");
  if (!snapshot && mode == LineSplicing::allow_whitespace) {
    const Source default_source(physical, diags);
    check(default_source.text() == source.text(), "the existing Source entry uses C++ splicing");
  }
  for (char character : {'x', 'y', 'z', 'w'}) {
    const auto logical = source.text().find(character);
    check(logical != source.text().npos && source.physical(static_cast<std::uint32_t>(logical)) == physical.find(character),
          "source maps point into the original bytes");
  }
}

void check_direct_edges(std::string_view physical, std::string_view adjacent, std::string_view relaxed) {
  for (const auto mode : {LineSplicing::adjacent, LineSplicing::allow_whitespace}) {
    std::vector<ycxx::lex::LexDiagnostic> diags;
    const Source source(physical, diags, false, mode);
    check(diags.empty() && source.text() == (mode == LineSplicing::adjacent ? adjacent : relaxed),
          "the direct splice rule handles physical newlines and each separating whitespace byte");
    for (const char marker : {'x', 'y'}) {
      const auto logical = source.text().find(marker);
      check(logical != source.text().npos && source.physical(static_cast<std::uint32_t>(logical)) == physical.find(marker),
            "the physical location survives the direct splice boundary");
    }
  }
}
}  // namespace

int main(int argc, char** argv) {
  if (argc == 1) {
    check_source(LineSplicing::allow_whitespace, false);
    check_source(LineSplicing::adjacent, false);
    check_direct_edges("x\\\r\n\\\ny", "xy\n", "xy\n");
    for (const char space : {' ', '\t', '\v', '\f'}) {
      check_direct_edges(std::string("x\\") + space + "\r\ny", std::string("x\\") + space + "\ny\n", "xy\n");
    }
  } else {
    const std::string_view mode = argv[1];
    check(mode == "allow_whitespace" || mode == "adjacent", "snapshot mode");
    check_source(mode == "adjacent" ? LineSplicing::adjacent : LineSplicing::allow_whitespace, true);
  }
  return ycxx::unit::result("unit.lex_source_splicing");
}

// #2596: <filesystem> compiles. Its `path` stream inserter calls `p.string<charT, traits>()`, a
// member template whose allocator default argument depends on the call's dependent arguments.
#include <filesystem>
#include <sstream>
#include <string>

std::string quoted(const std::filesystem::path& p) {
  std::ostringstream out;
  out << p;
  return out.str();
}

std::wstring wide(const std::filesystem::path& p) { return p.wstring(); }
std::u8string generic(const std::filesystem::path& p) { return p.generic_u8string(); }

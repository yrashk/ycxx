// Native static WebAssembly linker (wasm32 and wasm64, memory64 / table64, Tool Conventions
// linking v2 / reloc.* / target_features, GNU archive extraction).
// Implementation lives in wasm.cpp so edits do not cascade BMI rebuilds.
export module ycxx.link.wasm;

export import ycxx.obj;
export import ycxx.obj.archive;
import ycxx.link;
import std;

export namespace ycxx::link::wasm {

using archive_input = obj::archive::input;
using static_operand =
    std::variant<std::reference_wrapper<const obj::object>, std::reference_wrapper<const archive_input>>;

struct options {
  std::string entry = "_start";
  bool no_entry = false;
  std::vector<std::string> exports = {};
  bool export_memory = true;
  bool export_table = false;
  bool growable_table = false;
  bool stack_first = true;
  std::uint64_t stack_size = 65536;
  std::uint64_t global_base = 1024;
  std::uint64_t initial_memory = 0;
  std::optional<std::uint64_t> max_memory = std::nullopt;
  bool allow_undefined = false;
  std::vector<std::string> allow_undefined_symbols = {};
  bool check_features = true;
  bool gc_sections = true;
  bool emit_target_features = true;
  bool strip_debug = true;
  std::vector<std::string> export_if_defined = {};
  bool export_all = false;
  bool export_dynamic = false;
  std::vector<std::string> undefined = {};
  std::optional<std::size_t> direct_object_count = std::nullopt;
  bool operator==(const options&) const = default;
};

// GNU ar left-to-right archive member extraction with intra-archive fixed-point rescanning
// for WebAssembly relocatable objects.
std::expected<std::vector<obj::object>, std::string> select_archive_members(
    std::span<const static_operand> operands, std::span<const std::string> undefined = {});

// Links relocatable WebAssembly objects (uniformly wasm32 or uniformly wasm64) into a
// standalone WebAssembly 3.0 executable/reactor binary.
std::expected<std::vector<std::uint8_t>, std::string> link(std::span<const obj::object> objects,
                                                           const options& opts = {});

// Preserve a live undefined symbol and its referencing object for the shared link report.
std::expected<std::vector<std::uint8_t>, ycxx::link::error> link_with_diagnostics(
    std::span<const obj::object> objects, const options& opts = {});

}  // namespace ycxx::link::wasm

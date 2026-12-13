// WebAssembly 3.0 relocatable object encoder, decoder, LEB128/SLEB128 helpers, and section layout.
// Implementations live in wasm_write.cpp and wasm_read.cpp to avoid BMI rebuild cascades.
export module ycxx.obj.wasm;

export import ycxx.obj;
import std;

export namespace ycxx::obj::wasm {

// Minimal LEB128 / SLEB128 encoders.
void append_uleb32(std::vector<std::uint8_t>& out, std::uint32_t value);
void append_uleb64(std::vector<std::uint8_t>& out, std::uint64_t value);
void append_sleb32(std::vector<std::uint8_t>& out, std::int32_t value);
void append_sleb33(std::vector<std::uint8_t>& out, std::int64_t value);
void append_sleb64(std::vector<std::uint8_t>& out, std::int64_t value);

// Fixed-width maximally padded LEB128 / SLEB128 encoders for relocatable immediates
// (5 bytes for 32-bit, 10 bytes for 64-bit).
void append_uleb32_padded5(std::vector<std::uint8_t>& out, std::uint32_t value);
void append_sleb32_padded5(std::vector<std::uint8_t>& out, std::int32_t value);
void append_uleb64_padded10(std::vector<std::uint8_t>& out, std::uint64_t value);
void append_sleb64_padded10(std::vector<std::uint8_t>& out, std::int64_t value);

// Strict Wasm 3.0 LEB128 / SLEB128 decoders (accept valid overlong padded encodings up to
// ceil(N/7) bytes; reject truncated encodings, excessive length, and invalid unused high bits).
std::expected<std::uint32_t, std::string> decode_uleb32(std::span<const std::uint8_t> bytes, std::size_t& offset);
std::expected<std::uint64_t, std::string> decode_uleb64(std::span<const std::uint8_t> bytes, std::size_t& offset);
std::expected<std::int32_t, std::string> decode_sleb32(std::span<const std::uint8_t> bytes, std::size_t& offset);
std::expected<std::int64_t, std::string> decode_sleb33(std::span<const std::uint8_t> bytes, std::size_t& offset);
std::expected<std::int64_t, std::string> decode_sleb64(std::span<const std::uint8_t> bytes, std::size_t& offset);

// Computed 0-based section indices matching write_module's exact emission order.
struct section_layout {
  std::optional<std::uint32_t> type;
  std::optional<std::uint32_t> import_sec;
  std::optional<std::uint32_t> function;
  std::optional<std::uint32_t> table;
  std::optional<std::uint32_t> memory;
  std::optional<std::uint32_t> tag;
  std::optional<std::uint32_t> global;
  std::optional<std::uint32_t> export_sec;
  std::optional<std::uint32_t> start;
  std::optional<std::uint32_t> element;
  std::optional<std::uint32_t> data_count;
  std::optional<std::uint32_t> code;
  std::optional<std::uint32_t> data;
  std::optional<std::uint32_t> linking;
  std::optional<std::uint32_t> target_features;
  std::vector<std::uint32_t> custom_indices;  // 1:1 with module::custom_sections
  std::vector<std::uint32_t> reloc_indices;   // 1:1 with module::relocs
  std::uint32_t total_sections = 0;

  bool operator==(const section_layout&) const = default;
};

section_layout compute_section_layout(const module& m);

// Canonical minimal-LEB128 byte spans within the Code and Data section payloads, matching
// write_module's exact encoding. Used by read_module (to rebase padded-LEB relocations) and
// by ycxx.link.wasm (to map reloc.CODE / reloc.DATA offsets into body/segment buffers).
struct code_body_span {
  std::uint32_t body_offset = 0;  // start of body_size LEB128 in Code payload
  std::uint32_t expr_offset = 0;  // start of code_body::expr[0] in Code payload
  std::uint32_t expr_size = 0;
  bool operator==(const code_body_span&) const = default;
};

struct data_segment_span {
  std::uint32_t header_offset = 0;
  std::uint32_t offset_expr_offset = 0;
  std::uint32_t bytes_offset = 0;  // start of data_segment::bytes[0] in Data payload
  std::uint32_t bytes_size = 0;
  bool operator==(const data_segment_span&) const = default;
};

std::vector<code_body_span> compute_code_layout(const module& m);
std::vector<data_segment_span> compute_data_layout(const module& m);

// Resolves a symbol's effective name (falling back to the matching import field_name for
// undefined function/global/event/table symbols without WASM_SYM_EXPLICIT_NAME).
std::string_view symbol_display_name(const module& m, const symbol_info& sym) noexcept;

// Module-level binary encoder and decoder.
std::expected<std::vector<std::uint8_t>, std::string> write_module(const module& m);
std::expected<module, std::string> read_module(std::span<const std::byte> bytes, std::string_view name = "wasm");
inline std::expected<module, std::string> read_module(std::span<const std::uint8_t> bytes,
                                                      std::string_view name = "wasm") {
  return read_module(std::as_bytes(bytes), name);
}

// obj::object-level binary encoder and decoder (matching ycxx.obj.elf / ycxx.obj.macho).
std::expected<std::vector<std::uint8_t>, std::string> write_object(const object& o);
std::expected<object, std::string> read_object(std::span<const std::byte> bytes, std::string name);
inline std::expected<object, std::string> read_object(std::span<const std::uint8_t> bytes, std::string name) {
  return read_object(std::as_bytes(bytes), std::move(name));
}

}  // namespace ycxx::obj::wasm

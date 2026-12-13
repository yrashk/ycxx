// Hosted Linux x86-64 (#390) and AArch64 (#1991) executables: ELF relocatable objects, GNU
// archives and versioned shared objects, as a target C runtime and GCC-built libraries supply
// them, linked into a fixed-address dynamically linked executable that the target loader and C
// runtime start, with the inputs' `.eh_frame` merged and a `.eh_frame_hdr` for the unwinder.
// The same linker writes AArch64 shared objects (#1991, #2022). The design is
// docs/design/linux-hosted-link.md.
export module ycxx.link.elf.hosted;

import std;
export import ycxx.obj.archive;
export import ycxx.link.abi_manifest;
export import ycxx.link.elf.shared;

export namespace ycxx::link::elf::hosted {

enum class input_kind : std::uint8_t { object, archive, shared };

// One link operand in command-line order, with its bytes snapshotted at driver ingress.
struct input {
  input_kind kind;
  obj::archive::input file;
  bool as_needed = false;  // a shared object only becomes DT_NEEDED when it resolves a reference
};

struct options {
  std::string interpreter;                  // the target loader's absolute path, for PT_INTERP
  std::vector<std::string> undefined;       // names the link starts with as undefined (`-u`)
  std::vector<std::string> export_dynamic;  // definitions also exported to the loader
  // An AArch64 shared object (ET_DYN) with this DT_SONAME instead of an executable; it has no
  // interpreter. Its default-visible definitions are exported and can be interposed: references
  // to them, and to its undefined names, go through the GOT and PLT with GLOB_DAT, JUMP_SLOT and
  // ABS64 relocations; every other address in its data takes a RELATIVE one.
  std::optional<std::string> soname = std::nullopt;
  // Optional in-memory target ABI manifest for zero-sysroot dynamic linking (#3679).
  // When set, libraries described by the manifest are resolved in memory (as-needed) with
  // exact symbol-version checks against `target_version` without requiring `.so` files on disk.
  abi_manifest_kind manifest = abi_manifest_kind::none;
  abi_version target_version{};
};

std::expected<std::vector<std::uint8_t>, std::string> link(std::span<const input> inputs, const options& opts);

// The GNU linker scripts glibc installs in place of `libc.so` and `libm.so`: `GROUP`/`INPUT`
// lists of absolute paths, `AS_NEEDED` sublists and `OUTPUT_FORMAT`, with C comments.
struct script_input {
  std::string path;
  bool as_needed = false;
};
std::expected<std::vector<script_input>, std::string> read_script(std::string_view text);

// The kind of a link input by its leading bytes; nullopt for text, such as a linker script.
std::optional<input_kind> classify(std::string_view bytes);

}  // namespace ycxx::link::elf::hosted

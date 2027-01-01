// C23 file-scope reconciliation of normalized direct scalar function prototypes.
export module ycxx.c23.function_declarations;

import std;
import ycxx.ast;

export namespace ycxx::c23 {

// N3096 §6.7.6.3/4. A callback declaration can take an incomplete
// structure by value. Inline grouped formals still require scalar types.
bool supported_callback_declaration(ast::Interners& in, ast::QualType type);
bool supported_scalar_prototype(ast::Interners& in, ast::QualType type);

// File-scope functions and objects share the static and extern rules.
ast::Linkage file_scope_linkage(ast::DeclKind kind, ast::Storage storage, ast::Linkage prior);

struct PrototypeSite {
  ast::QualType type;
  ast::Loc at;

  bool operator==(const PrototypeSite&) const = default;
};

struct GnuPurityAttribute {
  enum class Kind { const_, pure };
  Kind kind;
  ast::Loc at;

  bool operator==(const GnuPurityAttribute&) const = default;
};

struct FunctionAsmLabel {
  ast::NameId spelling;
  ast::Loc at;
  ast::u32 width;

  bool operator==(const FunctionAsmLabel&) const = default;
};

struct FunctionDeclaration {
  ast::NameId name;
  PrototypeSite prototype;
  ast::Storage storage = ast::Storage::none;
  bool definition = false;
  std::optional<ast::Loc> gnu_nothrow = std::nullopt;
  std::optional<GnuPurityAttribute> gnu_purity = std::nullopt;
  std::optional<FunctionAsmLabel> asm_label = std::nullopt;
};

struct FunctionDeclarationGroup {
  // A group in one TU's ordinary file-scope namespace. Its native symbol is separate.
  ast::Fp128 identity;
  ast::Linkage linkage;
  PrototypeSite first;
  std::optional<PrototypeSite> definition;
  std::optional<ast::Loc> first_gnu_nothrow = std::nullopt;
  std::optional<GnuPurityAttribute> first_gnu_purity = std::nullopt;

  PrototypeSite visible{};
  std::optional<PrototypeSite> first_enum_component{};

  std::optional<FunctionAsmLabel> asm_label = std::nullopt;

  // A compatible integer spelling can leave the composite enum
  // unchanged. Keep the first distinct adjusted signature as a witness.
  std::optional<PrototypeSite> first_distinct = std::nullopt;

  bool operator==(const FunctionDeclarationGroup&) const = default;
};

enum class FunctionDeclarationProblem { unsupported_type, unsupported_storage, conflicting_linkage,
                                        incompatible_type, duplicate_definition, conflicting_gnu_purity,
                                        unsupported_asm_label_scope, conflicting_asm_label, asm_label_after_use,
                                        unsupported_enum_prototype_definition, unsupported_enum_prototype_after_use };

struct FunctionDeclarationError {
  FunctionDeclarationProblem problem;
  PrototypeSite declaration;
  std::optional<PrototypeSite> previous;
};

using LookupEnumInteger = std::function_ref<std::optional<ast::QualType>(ast::QualType)>;

// N3096 §§6.2.7, 6.7.2.2. Resolve an enum or enum pointer
// paired with its compatible integer type in a declaration group.
std::optional<ast::QualType> enum_composite(ast::Interners& in, ast::Compatibility mode,
                                            LookupEnumInteger lookup, ast::QualType current, ast::QualType next);

// N3096 §§6.2.7, 6.7.6.3. Direct scalar ABI shared by an enum
// and its compatible signed integer, after parameter adjustment.
bool signed_integer_signature(ast::Interners& in, ast::QualType signature, LookupEnumInteger integer);

// The defining TU checks the record visible at the declaration point.
using AdmitsRecordParameter = std::function_ref<bool(ast::QualType)>;

class FileScopeFunctions {
public:
  // The owner identifies a TU across edits. It must not be a fingerprint of its source bytes.
  FileScopeFunctions(ast::Interners& in, ast::Fp128 owner, ast::Compatibility mode = ast::Compatibility::spec)
      : in_(in), owner_(owner), mode_(mode) {}

  // Keep the written type separate from the composite visible after each declaration.
  std::expected<FunctionDeclarationGroup, FunctionDeclarationError> declare(const FunctionDeclaration& declaration,
      std::optional<LookupEnumInteger> lookup_enum_integer = std::nullopt,
      std::optional<ast::QualType> va_list_parameter = std::nullopt,
      std::optional<AdmitsRecordParameter> admits_record = std::nullopt);
  void note_use(ast::NameId name, ast::Loc at);
  std::optional<FunctionDeclarationGroup> lookup(ast::NameId name) const;

private:
  ast::Interners& in_;
  ast::Fp128 owner_;
  ast::Compatibility mode_;
  struct State {
    FunctionDeclarationGroup group;
    // First written enum at each position. Slot zero holds the result.
    std::vector<std::optional<PrototypeSite>> enum_sites{};
    std::optional<ast::Loc> first_use{};
  };
  std::unordered_map<ast::NameId, State> groups_;
  std::set<ast::QualType> checked_callbacks_;
};

}  // namespace ycxx::c23

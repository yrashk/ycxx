// C23 file-scope reconciliation of normalized direct scalar function prototypes.
export module ycxx.c23.function_declarations;

import std;
import ycxx.ast;

export namespace ycxx::c23 {

// Recognize the first-order C signatures used in grouped function-pointer typedefs.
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

struct FunctionDeclaration {
  ast::NameId name;
  PrototypeSite prototype;
  ast::Storage storage = ast::Storage::none;
  bool definition = false;
  std::optional<ast::Loc> gnu_nothrow = std::nullopt;
  std::optional<GnuPurityAttribute> gnu_purity = std::nullopt;
};

struct FunctionDeclarationGroup {
  // A group in one TU's ordinary file-scope namespace. Its native symbol is separate.
  ast::Fp128 identity;
  ast::Linkage linkage;
  PrototypeSite first;
  std::optional<PrototypeSite> definition;
  std::optional<ast::Loc> first_gnu_nothrow = std::nullopt;
  std::optional<GnuPurityAttribute> first_gnu_purity = std::nullopt;

  bool operator==(const FunctionDeclarationGroup&) const = default;
};

enum class FunctionDeclarationProblem { unsupported_type, unsupported_storage, conflicting_linkage,
                                        incompatible_type, duplicate_definition, conflicting_gnu_purity };

struct FunctionDeclarationError {
  FunctionDeclarationProblem problem;
  PrototypeSite declaration;
  std::optional<PrototypeSite> previous;
};

class FileScopeFunctions {
public:
  // The owner identifies a TU across edits. It must not be a fingerprint of its source bytes.
  FileScopeFunctions(ast::Interners& in, ast::Fp128 owner) : in_(in), owner_(owner) {}

  // Consume normalized file-scope declarations in source order. The visible type is the same
  // canonical prototype throughout this subset. Keep the original type for source diagnostics.
  std::expected<FunctionDeclarationGroup, FunctionDeclarationError> declare(const FunctionDeclaration& declaration);
  std::optional<FunctionDeclarationGroup> lookup(ast::NameId name) const;

private:
  ast::Interners& in_;
  ast::Fp128 owner_;
  std::unordered_map<ast::NameId, FunctionDeclarationGroup> groups_;
};

}  // namespace ycxx::c23

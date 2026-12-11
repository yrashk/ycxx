export module ycxx.sema.query;

import std;
import ycxx.ast;
import ycxx.json;
import ycxx.json.schema;
import ycxx.sema;

export namespace ycxx::sema::query {

struct Match {
  ast::NodeId node = ast::NodeId::none;
  ast::u32 begin = 0;
  ast::u32 end = 0;
};

class Query {
public:
  static const json::Json& schema();
  static std::expected<Query, json::SchemaError> compile(const json::Json& value);

  // Use the World that analyzed the root. Results are in tree preorder and the
  // ranges are half-open and item-relative.
  std::vector<Match> find(const World& world, const ast::Red& root) const;

private:
  enum class Op { kind, callee, all, any, not_, parent, ancestor, child, descendant };

  struct Predicate {
    Op op;
    bool (*is_kind)(const ast::Red&) = nullptr;
    std::string name{};
    std::vector<Predicate> operands{};

    bool matches(const World& world, const ast::Red& node) const;
  };

  explicit Query(Predicate predicate) : predicate_(std::move(predicate)) {}
  static Predicate lower(const json::Json& value);

  Predicate predicate_;
};

}  // namespace ycxx::sema::query

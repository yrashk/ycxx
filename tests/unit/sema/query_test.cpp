import std;
import ycxx.ast;
import ycxx.items;
import ycxx.json;
import ycxx.parse;
import ycxx.pp;
import ycxx.sema;
import ycxx.sema.query;
import ycxx.unit;

using namespace ycxx;
using sema::query::Match;
using sema::query::Query;
using unit::check;

namespace {

std::optional<Query> compile(std::string_view text) {
  const auto value = json::parse_strict(text);
  check(value.has_value(), text);
  if (!value) return {};
  auto query = Query::compile(*value);
  if (!query) {
    check(false, std::format("{} at {}: {}", text, query.error().pointer, query.error().message));
    return {};
  }
  return std::move(*query);
}

struct Example {
  std::string_view text;
  pp::Preprocessed source;
  items::Items items;
  ast::Interners interners;
  sema::World world{interners};
  parse::Program program;
  ast::NodeId body = ast::NodeId::none;
  ast::u32 item_index = 0;

  explicit Example(std::string_view cpp)
      : text(cpp), source(pp::preprocess(cpp)), items(items::split(source.region, {})),
        program(world, source.region, items) {
    check(!items.top.empty(), "the example has a top-level declaration");
    if (items.top.empty()) return;
    item_index = items.top.back();
    program.analyze_all();
    body = program.analyze_body(item_index).value.tree;
    check(program.diagnostics().empty() && body != ast::NodeId::none, cpp);
  }

  ast::Red root() const {
    const auto& item = items.items[item_index];
    return ast::Red(interners.ast, body, item.body_begin - item.begin);
  }

  std::string_view spelling(const Match& match) const {
    const auto& item = items.items[item_index];
    if (match.begin >= match.end || match.end > item.end - item.begin) return {};
    const auto begin = source.region.locs[item.begin + match.begin].offset;
    const auto end = source.region.locs[item.begin + match.end].offset;
    auto spelling = text.substr(begin, end - begin);
    return spelling.substr(0, spelling.find_last_not_of(" \t\r\n") + 1);
  }

  void expect(std::string_view selector, std::initializer_list<std::string_view> expected) const {
    const auto query = compile(selector);
    if (!query || body == ast::NodeId::none) return;
    const auto matches = query->find(world, root());
    std::vector<std::string_view> actual;
    for (const auto& match : matches) actual.push_back(spelling(match));
    check(std::ranges::equal(actual, expected), std::format("{} matched {}", selector, actual));
  }
};

void namespaces_and_overloads() {
  const Example example(R"cpp(
    namespace app {
      int poll(int);
      int poll(double);
      int repoll(int);
    }
    namespace other { int poll(int); }
    namespace alias = app;
    int poll(int);
    int run(int n) {
      using app::poll;
      while (n--) {
        poll(1);
        other::poll(2);
        poll(1);
      }
      return alias::poll(2.0) + ::poll(3) + app::repoll(4);
    }
  )cpp");

  constexpr auto in_loop = R"({"all":[{"kind":"call"},{"callee":"::app::poll"},{"ancestor":{"kind":"while"}}]})";
  example.expect(in_loop, {"poll(1)", "poll(1)"});
  example.expect(R"({"callee":"app::poll"})", {"poll(1)", "poll(1)", "alias::poll(2.0)"});
  example.expect(R"({"callee":"poll"})", {"::poll(3)"});
  example.expect(R"({"callee":"other::poll"})", {"other::poll(2)"});
  example.expect(R"({"callee":"repoll"})", {});
  example.expect(R"({"callee":"wrong::app::poll"})", {});

  if (example.body == ast::NodeId::none) return;
  const auto query = compile(in_loop);
  if (!query) return;
  const auto matches = query->find(example.world, example.root());
  if (matches.size() == 2)
    check(matches[0].node == matches[1].node && matches[0].end < matches[1].begin,
          "the same interned call has two ordered, disjoint token ranges");
}

void member_and_indirect_calls() {
  const Example example(R"cpp(
    namespace app {
      struct Sensor {
        int read();
        virtual int status() noexcept;
        Sensor& operator=(int);
      };
    }
    using app::Sensor;
    int read();
    int run(Sensor& sensor, int (*callback)(int)) {
      sensor.read();
      sensor = 3;
      return sensor.Sensor::status() + callback(4) + read();
    }
  )cpp");

  example.expect(R"({"callee":"app::Sensor::read"})", {"sensor.read()"});
  example.expect(R"({"callee":"app::Sensor::operator="})", {"sensor = 3"});
  example.expect(R"({"callee":"app::Sensor::status"})", {"sensor.Sensor::status()"});
  example.expect(R"({"callee":"callback"})", {});
  example.expect(R"({"all":[{"kind":"call"},{"not":{"any":[{"callee":"app::Sensor::read"},
                  {"callee":"app::Sensor::operator="},{"callee":"app::Sensor::status"},{"callee":"read"}]}}]})",
                 {"callback(4)"});
}

void control_flow_and_structure() {
  const Example example(R"cpp(
    int run(int n) {
      int value = 0;
      for (; n > 0; --n) {
        if (n == 1) continue;
        value += n;
      }
      do { --value; } while (value > 2);
      switch (n) {
        case 0: break;
        default: throw n;
      }
      return value ? 1 : 2;
    }
  )cpp");

  example.expect(R"({"kind":"declaration-statement"})", {"int value = 0;"});
  example.expect(R"({"all":[{"kind":"continue"},{"parent":{"kind":"if"}},{"ancestor":{"kind":"for"}}]})",
                 {"continue;"});
  example.expect(R"({"all":[{"kind":"continue"},{"parent":{"kind":"for"}}]})", {});
  example.expect(R"({"all":[{"kind":"if"},{"child":{"kind":"continue"}}]})", {"if (n == 1) continue;"});
  example.expect(R"({"all":[{"kind":"do"},{"descendant":{"kind":"expression-statement"}}]})",
                 {"do { --value; } while (value > 2);"});
  example.expect(R"({"all":[{"any":[{"kind":"break"},{"kind":"throw"}]},{"ancestor":{"kind":"switch"}}]})",
                 {"break;", "throw n"});
  example.expect(R"({"all":[{"kind":"literal"},{"parent":{"kind":"conditional"}}]})", {"1", "2"});
  example.expect(R"({"all":[{"kind":"return"},{"descendant":{"all":[{"kind":"literal"},
                  {"ancestor":{"kind":"conditional"}}]}}]})", {"return value ? 1 : 2;"});
  example.expect(R"({"all":[{"kind":"return"},{"child":{"kind":"literal"}}]})", {});
}

void conversions_and_subtrees() {
  const Example example(R"cpp(
    int poll();
    long run(int n) {
      if (n) { return poll(); }
      return 0;
    }
  )cpp");

  example.expect(R"({"all":[{"kind":"return"},{"child":{"callee":"poll"}}]})", {});
  example.expect(R"({"all":[{"kind":"return"},{"descendant":{"callee":"poll"}}]})", {"return poll();"});
  example.expect(R"({"all":[{"callee":"poll"},{"descendant":{"callee":"poll"}}]})", {});
  example.expect(R"({"all":[{"callee":"poll"},{"ancestor":{"callee":"poll"}}]})", {});

  const auto query = compile(R"({"all":[{"kind":"if"},{"parent":{"kind":"compound"}}]})");
  if (!query || example.body == ast::NodeId::none) return;
  const auto root = example.root();
  root.for_each_child([&](const ast::Red& child) {
    if (!child.is<ast::If>()) return;
    const auto matches = query->find(example.world, child);
    check(matches.size() == 1 && matches.front().node == child.id(),
          "a subtree query can see enclosing ancestors and visits only its own subtree");
  });
}

void invalid_queries() {
  struct Rejection {
    std::string_view text;
    std::string_view pointer;
    std::string_view highlighted;
  };
  constexpr Rejection examples[] = {
      {R"({"all":[{"kind":"typo"}]})", "/all/0/kind", R"("typo")"},
      {R"({"descendent":{"kind":"call"}})", "/descendent", R"("descendent")"},
      {R"({"parent":{"a/b~c":0}})", "/parent/a~1b~0c", R"("a/b~c")"},
      {R"({"any":[]})", "/any", "[]"},
      {R"({"all":false})", "/all", "false"},
      {R"({"any":[{"kind":"call"},7]})", "/any/1", "7"},
      {R"({"not":[]})", "/not", "[]"},
      {R"({"child":"call"})", "/child", R"("call")"},
      {R"({"ancestor":{}})", "/ancestor", "{}"},
      {R"({"callee":""})", "/callee", R"("")"},
      {R"({"callee":null})", "/callee", "null"},
      {R"({"callee":"poll","kind":"call"})", "", R"({"callee":"poll","kind":"call"})"},
      {"{}", "", "{}"},
      {"[]", "", "[]"},
  };

  for (const auto& example : examples) {
    const auto value = json::parse_strict(example.text);
    check(value.has_value(), example.text);
    if (!value) continue;
    const auto query = Query::compile(*value);
    check(!query && !query.error().invalid_schema && query.error().pointer == example.pointer &&
          example.text.substr(query.error().range.begin, query.error().range.end - query.error().range.begin) ==
              example.highlighted,
          std::format("invalid query {} highlights {}", example.text, example.pointer));
  }
}

}  // namespace

int main() {
  namespaces_and_overloads();
  member_and_indirect_calls();
  control_flow_and_structure();
  conversions_and_subtrees();
  invalid_queries();
  return unit::result("sema.query");
}

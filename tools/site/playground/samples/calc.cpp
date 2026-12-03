// ycxx.org/try: calc, a small language with functions, loops and recursion: a lexer, a parser,
// a bytecode compiler and a stack machine in one file. It runs four programs (primes, number
// theory, one with a syntax error, one that recurses forever) and prints a function's bytecode.
// The lexer and whole programs also run at compile time, in the static_asserts near the end.
//   ycxx cxx calc.cpp -o calc && ./calc
//   g++ -std=c++26 calc.cpp -o calc-gcc && ./calc-gcc
// Watch it rebuild (#1990). In one terminal:
//   ycxx cxx --watch --trace-engine=interactive calc.cpp -o calc
// and in another, edit and save. Each of these compiles one function again of about 75, and
// reuses the rest:
//   - the format in `print_listing`;
//   - an operator in `Vm::arith` (make `add` subtract, and see the programs go wrong);
//   - `Lexer::skip_space_and_comments` (let `//` start a comment too), which the static_asserts
//     evaluate again at compile time.
// expect-output: primes: 2 3 5 7 11 13 17 19 23 29
#include <cstdio>

namespace calc {

// ---------------------------------------------------------------------------------------------
// Text: a view of characters in the source

struct Text {
  const char* data = nullptr;
  int size = 0;

  constexpr char operator[](int i) const { return data[i]; }
  constexpr Text slice(int from, int count) const { return Text{data + from, count}; }
};

constexpr bool operator==(const Text& a, const Text& b) {
  if (a.size != b.size) return false;
  for (int i = 0; i < a.size; ++i)
    if (a[i] != b[i]) return false;
  return true;
}

constexpr Text text(const char* s) {
  int n = 0;
  while (s[n] != 0) ++n;
  return Text{s, n};
}

void print_text(Text t) { std::printf("%.*s", t.size, t.data); }

// ---------------------------------------------------------------------------------------------
// Tokens

enum class Tok : unsigned char {
  end, error, number, ident,
  lparen, rparen, lbrace, rbrace, semi, comma,
  plus, minus, star, slash, percent,
  less, less_eq, greater, greater_eq, eq_eq, bang_eq, assign, and_and, or_or, bang,
  kw_let, kw_while, kw_if, kw_else, kw_print, kw_fn, kw_return,
};

struct Token {
  Tok kind = Tok::end;
  int start = 0;  // where it is in the source, and how long
  int length = 0;
  int line = 1;
  int value = 0;  // for numbers
};

struct Keyword {
  Text spelling;
  Tok kind;
};

inline constexpr Keyword keywords[] = {
    {text("let"), Tok::kw_let},     {text("while"), Tok::kw_while}, {text("if"), Tok::kw_if},
    {text("else"), Tok::kw_else},   {text("print"), Tok::kw_print}, {text("fn"), Tok::kw_fn},
    {text("return"), Tok::kw_return},
};

constexpr bool is_digit(char c) { return c >= '0' && c <= '9'; }
constexpr bool is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
constexpr bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

class Lexer {
 public:
  constexpr explicit Lexer(const Text& source) : src_{source.data, source.size} {}

  constexpr Text spelling(const Token& t) const { return src_.slice(t.start, t.length); }

  constexpr Token next() {
    skip_space_and_comments();
    const int start = pos_;
    if (at_end()) return make(Tok::end, start);
    const char c = src_[pos_++];
    if (is_digit(c)) {
      int value = c - '0';
      while (!at_end() && is_digit(peek())) value = value * 10 + (src_[pos_++] - '0');
      Token t = make(Tok::number, start);
      t.value = value;
      return t;
    }
    if (is_alpha(c)) {
      while (!at_end() && (is_alpha(peek()) || is_digit(peek()))) ++pos_;
      const Text word = src_.slice(start, pos_ - start);
      for (const Keyword& k : keywords)
        if (k.spelling == word) return make(k.kind, start);
      return make(Tok::ident, start);
    }
    switch (c) {
      case '(': return make(Tok::lparen, start);
      case ')': return make(Tok::rparen, start);
      case '{': return make(Tok::lbrace, start);
      case '}': return make(Tok::rbrace, start);
      case ';': return make(Tok::semi, start);
      case ',': return make(Tok::comma, start);
      case '+': return make(Tok::plus, start);
      case '-': return make(Tok::minus, start);
      case '*': return make(Tok::star, start);
      case '/': return make(Tok::slash, start);
      case '%': return make(Tok::percent, start);
      case '<': return make(match('=') ? Tok::less_eq : Tok::less, start);
      case '>': return make(match('=') ? Tok::greater_eq : Tok::greater, start);
      case '=': return make(match('=') ? Tok::eq_eq : Tok::assign, start);
      case '!': return make(match('=') ? Tok::bang_eq : Tok::bang, start);
      case '&': return make(match('&') ? Tok::and_and : Tok::error, start);
      case '|': return make(match('|') ? Tok::or_or : Tok::error, start);
      default: return make(Tok::error, start);
    }
  }

 private:
  constexpr bool at_end() const { return pos_ >= src_.size; }
  constexpr char peek() const { return src_[pos_]; }
  constexpr bool match(char c) {
    if (at_end() || peek() != c) return false;
    ++pos_;
    return true;
  }
  constexpr void skip_space_and_comments() {
    while (!at_end()) {
      if (peek() == '\n') ++line_;
      if (is_space(peek())) {
        ++pos_;
      } else if (peek() == '#') {
        while (!at_end() && peek() != '\n') ++pos_;
      } else {
        return;
      }
    }
  }
  constexpr Token make(Tok kind, int start) const {
    return Token{.kind = kind, .start = start, .length = pos_ - start, .line = line_};
  }

  Text src_;
  int pos_ = 0;
  int line_ = 1;
};

// ---------------------------------------------------------------------------------------------
// Syntax tree: nodes live in a fixed arena and refer to each other by index.

enum class Kind : unsigned char {
  number, variable, unary, binary, logical, call,       // expressions
  let, assign, print, expr, block, while_, if_, return_, // statements
  function,
};

inline constexpr int none = -1;
inline constexpr int max_args = 4;

struct Node {
  Kind kind = Kind::number;
  Tok op = Tok::end;
  int value = 0;
  Text name;
  int a = none, b = none, c = none;  // children: operands, condition, branches, body
  int next = none;                   // the next statement in a block or argument in a call
  int line = 1;
};

template <int Capacity>
struct Arena {
  Node nodes[Capacity];
  int size = 0;

  constexpr int add(Node n) {
    if (size == Capacity) return none;
    nodes[size] = n;
    return size++;
  }
  constexpr Node& operator[](int i) { return nodes[i]; }
  constexpr const Node& operator[](int i) const { return nodes[i]; }
};

struct Error {
  int line = 0;
  const char* message = "";
  constexpr explicit operator bool() const { return line != 0; }
};

// ---------------------------------------------------------------------------------------------
// Parser: recursive descent for statements, precedence climbing for expressions.

struct Precedence {
  Tok op;
  int level;
};

inline constexpr Precedence binary_ops[] = {
    {Tok::or_or, 1},   {Tok::and_and, 2},    {Tok::eq_eq, 3}, {Tok::bang_eq, 3},
    {Tok::less, 4},    {Tok::less_eq, 4},    {Tok::greater, 4}, {Tok::greater_eq, 4},
    {Tok::plus, 5},    {Tok::minus, 5},      {Tok::star, 6},  {Tok::slash, 6},
    {Tok::percent, 6},
};

constexpr int precedence(Tok op) {
  for (const Precedence& p : binary_ops)
    if (p.op == op) return p.level;
  return 0;
}

template <int Capacity>
class Parser {
 public:
  constexpr Parser(Text source, Arena<Capacity>& arena) : lex_(source), ast_(arena) {
    advance();
  }

  // The program is a list of statements and functions; returns the first, or `none`.
  constexpr int program() {
    int first = none, last = none;
    while (cur_.kind != Tok::end && !error_) {
      const int s = statement();
      if (s == none) break;
      link(first, last, s);
    }
    return first;
  }

  constexpr Error error() const { return error_; }

 private:
  constexpr void advance() {
    prev_ = cur_;
    cur_ = lex_.next();
    if (cur_.kind == Tok::error) fail("unexpected character");
  }
  constexpr bool accept(Tok k) {
    if (cur_.kind != k) return false;
    advance();
    return true;
  }
  constexpr bool expect(Tok k, const char* message) {
    if (accept(k)) return true;
    fail(message);
    return false;
  }
  constexpr int fail(const char* message) {
    if (!error_) error_ = Error{cur_.line, message};
    return none;
  }
  constexpr int add(Node n) {
    n.line = prev_.line;
    const int i = ast_.add(n);
    return i == none ? fail("program too large") : i;
  }
  constexpr void link(int& first, int& last, int node) {
    if (first == none) first = node;
    else ast_[last].next = node;
    last = node;
  }

  constexpr int statement() {
    if (accept(Tok::kw_fn)) return function();
    if (accept(Tok::kw_let)) {
      if (!expect(Tok::ident, "expected a name after 'let'")) return none;
      const Text name = lex_.spelling(prev_);
      if (!expect(Tok::assign, "expected '=' after the name")) return none;
      const int init = expression();
      expect(Tok::semi, "expected ';'");
      return add(Node{.kind = Kind::let, .name = name, .a = init});
    }
    if (accept(Tok::kw_print)) {
      const int e = expression();
      expect(Tok::semi, "expected ';'");
      return add(Node{.kind = Kind::print, .a = e});
    }
    if (accept(Tok::kw_return)) {
      const int e = expression();
      expect(Tok::semi, "expected ';'");
      return add(Node{.kind = Kind::return_, .a = e});
    }
    if (accept(Tok::kw_while)) {
      const int cond = parenthesized();
      const int body = block();
      return add(Node{.kind = Kind::while_, .a = cond, .b = body});
    }
    if (accept(Tok::kw_if)) {
      const int cond = parenthesized();
      const int then = block();
      int otherwise = none;
      if (accept(Tok::kw_else)) otherwise = cur_.kind == Tok::kw_if ? statement() : block();
      return add(Node{.kind = Kind::if_, .a = cond, .b = then, .c = otherwise});
    }
    if (cur_.kind == Tok::lbrace) return block();
    if (cur_.kind == Tok::ident) {
      const Token name = cur_;
      advance();
      if (accept(Tok::assign)) {
        const int value = expression();
        expect(Tok::semi, "expected ';'");
        return add(Node{.kind = Kind::assign, .name = lex_.spelling(name), .a = value});
      }
      const int e = postfix(name);
      expect(Tok::semi, "expected ';'");
      return add(Node{.kind = Kind::expr, .a = e});
    }
    const int e = expression();
    expect(Tok::semi, "expected ';'");
    return add(Node{.kind = Kind::expr, .a = e});
  }

  constexpr int function() {
    if (!expect(Tok::ident, "expected a function name")) return none;
    const Text name = lex_.spelling(prev_);
    expect(Tok::lparen, "expected '('");
    int first = none, last = none, count = 0;
    if (cur_.kind != Tok::rparen) {
      do {
        if (!expect(Tok::ident, "expected a parameter name")) return none;
        link(first, last, add(Node{.kind = Kind::variable, .name = lex_.spelling(prev_)}));
        ++count;
      } while (accept(Tok::comma));
    }
    expect(Tok::rparen, "expected ')'");
    if (count > max_args) return fail("too many parameters");
    const int body = block();
    return add(Node{.kind = Kind::function, .value = count, .name = name, .a = first, .b = body});
  }

  constexpr int block() {
    if (!expect(Tok::lbrace, "expected '{'")) return none;
    int first = none, last = none;
    while (cur_.kind != Tok::rbrace && cur_.kind != Tok::end && !error_) link(first, last, statement());
    expect(Tok::rbrace, "expected '}'");
    return add(Node{.kind = Kind::block, .a = first});
  }

  constexpr int parenthesized() {
    expect(Tok::lparen, "expected '('");
    const int e = expression();
    expect(Tok::rparen, "expected ')'");
    return e;
  }

  constexpr int expression(int min_level = 1) {
    int lhs = unary();
    while (!error_) {
      const Tok op = cur_.kind;
      const int level = precedence(op);
      if (level < min_level || level == 0) break;
      advance();
      const int rhs = expression(level + 1);
      const Kind kind = op == Tok::and_and || op == Tok::or_or ? Kind::logical : Kind::binary;
      lhs = add(Node{.kind = kind, .op = op, .a = lhs, .b = rhs});
    }
    return lhs;
  }

  constexpr int unary() {
    if (accept(Tok::minus) || accept(Tok::bang)) {
      const Tok op = prev_.kind;
      const int operand = unary();
      return add(Node{.kind = Kind::unary, .op = op, .a = operand});
    }
    return primary();
  }

  constexpr int primary() {
    if (accept(Tok::number)) return add(Node{.kind = Kind::number, .value = prev_.value});
    if (accept(Tok::lparen)) {
      const int e = expression();
      expect(Tok::rparen, "expected ')'");
      return e;
    }
    if (accept(Tok::ident)) return postfix(prev_);
    return fail("expected an expression");
  }

  constexpr int postfix(Token name) {
    if (!accept(Tok::lparen)) return add(Node{.kind = Kind::variable, .name = lex_.spelling(name)});
    int first = none, last = none, count = 0;
    if (cur_.kind != Tok::rparen) {
      do {
        link(first, last, expression());
        ++count;
      } while (accept(Tok::comma));
    }
    expect(Tok::rparen, "expected ')' after the arguments");
    return add(Node{.kind = Kind::call, .value = count, .name = lex_.spelling(name), .a = first});
  }

  Lexer lex_;
  Arena<Capacity>& ast_;
  Token cur_, prev_;
  Error error_;
};

// ---------------------------------------------------------------------------------------------
// Bytecode

enum class Op : unsigned char {
  push, load, store, pop,
  add, sub, mul, div, mod, neg, not_,
  lt, le, gt, ge, eq, ne,
  jump, jump_if_false, jump_if_true,
  call, ret, print, halt,
};

inline constexpr Text op_names[] = {
    text("push"), text("load"), text("store"), text("pop"), text("add"), text("sub"), text("mul"), text("div"), text("mod"), text("neg"), text("not"),
    text("lt"), text("le"), text("gt"), text("ge"), text("eq"), text("ne"), text("jump"), text("jump_if_false"), text("jump_if_true"),
    text("call"), text("ret"), text("print"), text("halt"),
};

static_assert(sizeof(op_names) / sizeof(op_names[0]) == static_cast<int>(Op::halt) + 1,
              "every opcode has a name");

struct Instr {
  Op op = Op::halt;
  int arg = 0;
};

struct Function {
  Text name;
  int arity = 0;
  int entry = 0;   // first instruction
  int locals = 0;  // slots, parameters first
};

inline constexpr int max_code = 512;
inline constexpr int max_functions = 16;
inline constexpr int max_locals = 16;

struct Program {
  Instr code[max_code];
  int size = 0;
  Function functions[max_functions];
  int function_count = 0;
  Error error;

  constexpr const Function* find(Text name) const {
    for (int i = 0; i < function_count; ++i)
      if (functions[i].name == name) return &functions[i];
    return nullptr;
  }
};

// Compiles the tree into one code array: main's code first, then each function's.
template <int Capacity>
class Compiler {
 public:
  constexpr Compiler(const Arena<Capacity>& ast, Program& out) : ast_(ast), out_(out) {}

  constexpr void compile(int first) {
    // Functions are declared before any code, so calls can precede definitions.
    for (int s = first; s != none; s = ast_[s].next)
      if (ast_[s].kind == Kind::function) declare(ast_[s]);
    begin_function(out_.functions[0]);
    for (int s = first; s != none; s = ast_[s].next)
      if (ast_[s].kind != Kind::function) statement(s);
    emit(Op::halt);
    end_function(out_.functions[0]);
    int index = 1;
    for (int s = first; s != none; s = ast_[s].next)
      if (ast_[s].kind == Kind::function) define(ast_[s], out_.functions[index++]);
  }

 private:
  constexpr void fail(int line, const char* message) {
    if (!out_.error) out_.error = Error{line, message};
  }
  constexpr int emit(Op op, int arg = 0) {
    if (out_.size == max_code) {
      fail(1, "program too large");
      return 0;
    }
    out_.code[out_.size] = Instr{op, arg};
    return out_.size++;
  }
  constexpr void patch(int at) { out_.code[at].arg = out_.size; }

  constexpr void declare(const Node& fn) {
    if (out_.function_count == 0) out_.functions[out_.function_count++] = Function{.name = text("main")};
    if (out_.find(fn.name)) return fail(fn.line, "function defined twice");
    if (out_.function_count == max_functions) return fail(fn.line, "too many functions");
    out_.functions[out_.function_count++] = Function{.name = fn.name, .arity = fn.value};
  }

  constexpr void begin_function(Function& f) {
    if (out_.function_count == 0) out_.function_count = 1, f.name = text("main");
    f.entry = out_.size;
    local_count_ = 0;
  }
  constexpr void end_function(Function& f) { f.locals = local_count_; }

  constexpr void define(const Node& fn, Function& f) {
    begin_function(f);
    for (int p = fn.a; p != none; p = ast_[p].next) slot(ast_[p].name, ast_[p].line, true);
    statement(fn.b);
    emit(Op::push, 0);  // falling off the end returns 0
    emit(Op::ret);
    end_function(f);
  }

  // A variable's slot; `create` makes one for `let` and parameters.
  constexpr int slot(Text name, int line, bool create) {
    for (int i = 0; i < local_count_; ++i)
      if (locals_[i] == name) return i;
    if (!create) {
      fail(line, "use of an undeclared variable");
      return 0;
    }
    if (local_count_ == max_locals) {
      fail(line, "too many variables");
      return 0;
    }
    locals_[local_count_] = name;
    return local_count_++;
  }

  constexpr void statement(int s) {
    if (s == none) return;
    const Node& n = ast_[s];
    switch (n.kind) {
      case Kind::let:
        expression(n.a);
        emit(Op::store, slot(n.name, n.line, true));
        break;
      case Kind::assign:
        expression(n.a);
        emit(Op::store, slot(n.name, n.line, false));
        break;
      case Kind::print:
        expression(n.a);
        emit(Op::print);
        break;
      case Kind::expr:
        expression(n.a);
        emit(Op::pop);
        break;
      case Kind::return_:
        expression(n.a);
        emit(Op::ret);
        break;
      case Kind::block:
        for (int c = n.a; c != none; c = ast_[c].next) statement(c);
        break;
      case Kind::while_: {
        const int top = out_.size;
        expression(n.a);
        const int exit = emit(Op::jump_if_false);
        statement(n.b);
        emit(Op::jump, top);
        patch(exit);
        break;
      }
      case Kind::if_: {
        expression(n.a);
        const int skip = emit(Op::jump_if_false);
        statement(n.b);
        if (n.c == none) {
          patch(skip);
        } else {
          const int done = emit(Op::jump);
          patch(skip);
          statement(n.c);
          patch(done);
        }
        break;
      }
      case Kind::function:
        fail(n.line, "functions must be defined at the top level");
        break;
      default:
        fail(n.line, "expected a statement");
    }
  }

  constexpr void expression(int e) {
    if (e == none) return fail(1, "missing expression");
    const Node& n = ast_[e];
    switch (n.kind) {
      case Kind::number: emit(Op::push, n.value); break;
      case Kind::variable: emit(Op::load, slot(n.name, n.line, false)); break;
      case Kind::unary:
        expression(n.a);
        emit(n.op == Tok::minus ? Op::neg : Op::not_);
        break;
      case Kind::binary:
        expression(n.a);
        expression(n.b);
        emit(binary_op(n.op));
        break;
      case Kind::logical: {
        // a && b: if a is false, the result is a (0); a || b: if a is true, the result is 1.
        expression(n.a);
        emit(Op::not_);
        emit(Op::not_);
        const int shortcut = emit(n.op == Tok::and_and ? Op::jump_if_false : Op::jump_if_true);
        expression(n.b);
        emit(Op::not_);
        emit(Op::not_);
        const int done = emit(Op::jump);
        patch(shortcut);
        emit(Op::push, n.op == Tok::and_and ? 0 : 1);
        patch(done);
        break;
      }
      case Kind::call: {
        const Function* f = out_.find(n.name);
        if (!f) return fail(n.line, "call of an undefined function");
        if (f->arity != n.value) return fail(n.line, "wrong number of arguments");
        for (int a = n.a; a != none; a = ast_[a].next) expression(a);
        emit(Op::call, static_cast<int>(f - out_.functions));
        break;
      }
      default: fail(n.line, "expected an expression");
    }
  }

  static constexpr Op binary_op(Tok t) {
    switch (t) {
      case Tok::plus: return Op::add;
      case Tok::minus: return Op::sub;
      case Tok::star: return Op::mul;
      case Tok::slash: return Op::div;
      case Tok::percent: return Op::mod;
      case Tok::less: return Op::lt;
      case Tok::less_eq: return Op::le;
      case Tok::greater: return Op::gt;
      case Tok::greater_eq: return Op::ge;
      case Tok::eq_eq: return Op::eq;
      default: return Op::ne;
    }
  }

  const Arena<Capacity>& ast_;
  Program& out_;
  Text locals_[max_locals];
  int local_count_ = 0;
};

// ---------------------------------------------------------------------------------------------
// The machine

inline constexpr int max_output = 32;

struct Output {
  int values[max_output] = {};  // a constant expression copies the whole result
  int count = 0;
  constexpr void push(int v) {
    if (count < max_output) values[count++] = v;
  }
};

enum class Status : unsigned char { ok, parse_error, compile_error, stack_overflow, division_by_zero, step_limit };

struct Result {
  Status status = Status::ok;
  Error error;
  Output output;
  int steps = 0;
};

class Vm {
 public:
  constexpr Vm(const Program& p, Result& r) : program_(p), result_(r) {}

  constexpr void run(int step_limit) {
    const Function& main = program_.functions[0];
    if (!enter(main, 0)) return;
    int pc = main.entry;
    while (result_.status == Status::ok) {
      if (++result_.steps > step_limit) return stop(Status::step_limit);
      const Instr in = program_.code[pc++];
      switch (in.op) {
        case Op::push: push(in.arg); break;
        case Op::load: push(stack_[frame().base + in.arg]); break;
        case Op::store: stack_[frame().base + in.arg] = pop(); break;
        case Op::pop: pop(); break;
        case Op::neg: push(-pop()); break;
        case Op::not_: push(pop() == 0); break;
        case Op::jump: pc = in.arg; break;
        case Op::jump_if_false: if (pop() == 0) pc = in.arg; break;
        case Op::jump_if_true: if (pop() != 0) pc = in.arg; break;
        case Op::print: result_.output.push(pop()); break;
        case Op::call: {
          const Function& f = program_.functions[in.arg];
          frames_[depth_ - 1].return_pc = pc;
          if (!enter(f, f.arity)) return;
          pc = f.entry;
          break;
        }
        case Op::ret: {
          const int value = pop();
          const Frame done = frames_[--depth_];
          sp_ = done.base;
          push(value);
          pc = frames_[depth_ - 1].return_pc;
          break;
        }
        case Op::halt: return;
        default: {
          const int rhs = pop();
          const int lhs = pop();
          push(arith(in.op, lhs, rhs));
        }
      }
    }
  }

 private:
  struct Frame {
    int base = 0;
    int return_pc = 0;
  };
  static constexpr int max_stack = 256;
  static constexpr int max_depth = 32;

  constexpr void stop(Status s) {
    if (result_.status == Status::ok) result_.status = s;
  }
  constexpr Frame& frame() { return frames_[depth_ - 1]; }
  constexpr void push(int v) {
    if (sp_ == max_stack) return stop(Status::stack_overflow);
    stack_[sp_++] = v;
  }
  constexpr int pop() { return sp_ > 0 ? stack_[--sp_] : 0; }

  // The arguments are already on the stack: they become the first locals.
  constexpr bool enter(const Function& f, int arguments) {
    if (depth_ == max_depth || sp_ - arguments + f.locals >= max_stack) {
      stop(Status::stack_overflow);
      return false;
    }
    const int base = sp_ - arguments;
    for (int i = arguments; i < f.locals; ++i) stack_[base + i] = 0;
    sp_ = base + f.locals;
    frames_[depth_++] = Frame{.base = base};
    return true;
  }

  constexpr int arith(Op op, int lhs, int rhs) {
    switch (op) {
      case Op::add: return lhs + rhs;
      case Op::sub: return lhs - rhs;
      case Op::mul: return lhs * rhs;
      case Op::div:
      case Op::mod:
        if (rhs == 0) {
          stop(Status::division_by_zero);
          return 0;
        }
        return op == Op::div ? lhs / rhs : lhs % rhs;
      case Op::lt: return lhs < rhs;
      case Op::le: return lhs <= rhs;
      case Op::gt: return lhs > rhs;
      case Op::ge: return lhs >= rhs;
      case Op::eq: return lhs == rhs;
      default: return lhs != rhs;
    }
  }

  const Program& program_;
  Result& result_;
  int stack_[max_stack] = {};
  int sp_ = 0;
  Frame frames_[max_depth];
  int depth_ = 0;
};

// Parses, compiles and runs `source`: the whole pipeline, usable in constant expressions.
constexpr Result run(Text source, Program& program, int step_limit = 200000) {
  Result result;
  Arena<400> ast;
  Parser<400> parser(source, ast);
  const int first = parser.program();
  if (parser.error()) {
    result.status = Status::parse_error;
    result.error = parser.error();
    return result;
  }
  Compiler<400> compiler(ast, program);
  compiler.compile(first);
  if (program.error) {
    result.status = Status::compile_error;
    result.error = program.error;
    return result;
  }
  Vm(program, result).run(step_limit);
  return result;
}

constexpr Result run(Text source) {
  Program program;
  return run(source, program);
}

}  // namespace calc

// ---------------------------------------------------------------------------------------------
// The programs

using calc::Text;
using calc::text;

inline constexpr Text primes = text(R"(
  fn is_prime(n) {
    if (n < 2) { return 0; }
    let d = 2;
    while (d * d <= n) {
      if (n % d == 0) { return 0; }
      d = d + 1;
    }
    return 1;
  }
  let found = 0;
  let n = 2;
  while (found < 10) {
    if (is_prime(n)) { print n; found = found + 1; }
    n = n + 1;
  }
)");

inline constexpr Text numbers = text(R"(
  # Euclid, iteratively and recursively
  fn gcd(a, b) {
    while (b != 0) { let t = b; b = a % b; a = t; }
    return a;
  }
  fn gcd_rec(a, b) {
    if (b == 0) { return a; }
    return gcd_rec(b, a % b);
  }
  fn fib(n) {
    let a = 0; let b = 1;
    while (n > 0) { let t = a + b; a = b; b = t; n = n - 1; }
    return a;
  }
  fn collatz(n) {
    let steps = 0;
    while (n != 1) {
      if (n % 2 == 0) { n = n / 2; } else { n = 3 * n + 1; }
      steps = steps + 1;
    }
    return steps;
  }
  print gcd(1071, 462);
  print gcd_rec(1071, 462);
  print fib(20);
  print collatz(27);
  print 1 < 2 && 3 > 4 || !0;
)");

inline constexpr Text broken = text(R"(
  let x = 1;
  let y = (x + ;
)");

inline constexpr Text runaway = text(R"(
  fn down(n) { return down(n + 1); }
  print down(0);
)");

// The lexer, checked by the constant evaluator: a wrong answer stops the build.
constexpr int count_tokens(const Text& source) {
  calc::Lexer lexer(source);
  int n = 0;
  for (calc::Tok t = lexer.next().kind; t != calc::Tok::end && t != calc::Tok::error; t = lexer.next().kind) ++n;
  return n;
}
constexpr calc::Tok first_token(const Text& source) { return calc::Lexer(source).next().kind; }

static_assert(calc::precedence(calc::Tok::star) > calc::precedence(calc::Tok::plus));
static_assert(calc::precedence(calc::Tok::and_and) > calc::precedence(calc::Tok::or_or));
static_assert(text("while") == text("while") && !(text("while") == text("whale")));
static_assert(first_token(text("  # a comment\n  while")) == calc::Tok::kw_while);
static_assert(first_token(text("<=")) == calc::Tok::less_eq);
static_assert(count_tokens(text("let x = (1 + 2) * 3;")) == 11);
static_assert(count_tokens(primes) == 97);

// calc::run is constexpr too: whole programs run at compile time, parser, compiler and machine.
static_assert(calc::run(text("print 6 * 7;")).output.values[0] == 42);
static_assert(calc::run(primes).output.values[9] == 29);
static_assert(calc::run(broken).status == calc::Status::parse_error);

// ---------------------------------------------------------------------------------------------
// Run time

constexpr const char* status_name(calc::Status s) {
  switch (s) {
    case calc::Status::ok: return "ok";
    case calc::Status::parse_error: return "parse error";
    case calc::Status::compile_error: return "compile error";
    case calc::Status::stack_overflow: return "stack overflow";
    case calc::Status::division_by_zero: return "division by zero";
    case calc::Status::step_limit: return "step limit";
  }
  return "?";
}

void print_result(const char* label, const calc::Result& r) {
  std::printf("%s:", label);
  for (int i = 0; i < r.output.count; ++i) std::printf(" %d", r.output.values[i]);
  if (r.status != calc::Status::ok) {
    std::printf(" [%s", status_name(r.status));
    if (r.error) std::printf(" at line %d: %s", r.error.line, r.error.message);
    std::printf("]");
  }
  std::printf("\n");
}

// Prints one function's bytecode.
void print_listing(const calc::Program& p, Text name) {
  const calc::Function* f = p.find(name);
  if (!f) return;
  const int end = f + 1 < p.functions + p.function_count ? (f + 1)->entry : p.size;
  std::printf("bytecode of ");
  calc::print_text(name);
  std::printf(" (%d parameters, %d locals):\n", f->arity, f->locals);
  for (int i = f->entry; i < end; ++i) {
    const calc::Instr in = p.code[i];
    const Text op = calc::op_names[static_cast<int>(in.op)];
    std::printf("  %3d  %-14.*s", i, op.size, op.data);
    switch (in.op) {
      case calc::Op::push:
      case calc::Op::load:
      case calc::Op::store:
      case calc::Op::jump:
      case calc::Op::jump_if_false:
      case calc::Op::jump_if_true:
        std::printf("%d", in.arg);
        break;
      case calc::Op::call:
        calc::print_text(p.functions[in.arg].name);
        break;
      default:
        break;
    }
    std::printf("\n");
  }
}

int main() {
  calc::Program program;
  const calc::Result r = calc::run(primes, program);
  print_result("primes", r);
  print_result("numbers", calc::run(numbers));
  print_result("broken", calc::run(broken));
  print_result("runaway", calc::run(runaway));
  std::printf("%d steps for the primes\n", r.steps);
  print_listing(program, text("is_prime"));
  return r.status == calc::Status::ok ? 0 : 1;
}

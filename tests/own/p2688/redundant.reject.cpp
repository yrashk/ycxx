// P2688R6 §8.2, §11, §11.1: a redundant case, and a case that cannot match, are errors.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx the static check is compiled out under ycxx (#1924)
#include <expected>
#include <string>
#include <variant>

void use(int);

void boolean(bool value) {
  match (value) { //! error
    case true => ;
    case false => ;
    case _ => ;
  }
}

void projection(std::variant<int, std::string> value) {
  match (value) { //! error
    case { int i } => use(i);
    case { std::string s } => use(s.size());
    case { double d } => use(d);
  }
}

void expected(std::expected<int, std::string> result) {
  match (result) { //! error
    case { int value } => use(value);
    case { std::string error } => use(error.size());
    case _ => ;
  }
}

// variant's valueless state is residual: the wildcard stays useful.
void variant(std::variant<int, std::string> value) {
  match (value) {
    case { int i } => use(i);
    case { std::string s } => use(s.size());
    case _ => ;
  }
}

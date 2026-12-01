// P2688R6 §11: a match selection must cover every required state.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx the static check is compiled out under ycxx (#1924)
#include <optional>

void boolean(bool value) {
  match (value) { //! error
    case true => ;
  }
}

void nested(std::optional<bool> value) {
  match (value) { //! error
    case { true } => ;
    case {} => ;
  }
}

void pair(bool a, bool b) {
  match (a, b) { //! error
    case [true, _] => ;
    case [_, true] => ;
  }
}

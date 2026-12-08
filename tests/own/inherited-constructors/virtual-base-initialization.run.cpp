// CHECKS: complete-object shared-virtual-base both-nonvirtual-bases
#include "../coverage-checks.h"

int trace;
int mark(int digit) { trace = trace * 10 + digit; return digit; }
int argument() { mark(2); return 7; }

struct Virtual {
  int value;
  explicit Virtual(int value) : value(mark(value)) {}
};
struct Ordinary {
  int member;
  Ordinary() : member(mark(3)) {}
};
struct WithVirtual : virtual Virtual, Ordinary { using Virtual::Virtual; };

struct Origin { explicit Origin(int digit) { mark(digit); } };
struct Shared : Origin { using Origin::Origin; };
struct Left : virtual Shared { using Shared::Shared; int left = mark(5); };
struct Right : virtual Shared { using Shared::Shared; int right = mark(6); };
struct Diamond : Left, Right { using Left::Left; using Right::Right; };

int main() {
  ycxx_test::Checks<3> checks;
  WithVirtual whole(argument());
  checks.check("complete-object", trace == 273 && whole.value == 7 && whole.member == 3);
  trace = 0;
  Diamond diamond(argument());
  checks.check("shared-virtual-base", trace == 2756);
  checks.check("both-nonvirtual-bases", diamond.left == 5 && diamond.right == 6);
  checks.report();
  return checks.passed() ? 0 : 1;
}

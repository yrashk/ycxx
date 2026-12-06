// CHECKS: count root-left-key c-w handle-null lp
#include "../coverage-checks.h"
// δ s1 (#86): `struct S` and `class C` elaborated type specifiers, a pointer to a struct that is
// never defined, a class with public members, a struct first declared by an elaborated type
// specifier in a block ([dcl.type.elab], [class.name], [basic.scope.pdecl]).
// EXIT: 0
struct Opaque;
Opaque* handle = nullptr;

class Box {
public:
  int w;
  int h;
};

struct Tree {
  int key;
  struct Tree* left;
  struct Tree* right;
};

int count(struct Tree* t) {
  if (t == nullptr) return 0;
  return 1 + count(t->left) + count(t->right);
}

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  struct Tree leaves[2] = {{1, nullptr, nullptr}, {3, nullptr, nullptr}};
  struct Tree root = {2, &leaves[0], &leaves[1]};
  checks.fail_if("count", (count(&root) != 3) ? true : false);
  checks.fail_if("root-left-key", (root.left->key + root.right->key != 4) ? true : false);
  class Box b = {2, 3};
  Box c = b;
  checks.fail_if("c-w", (c.w * c.h != 6) ? true : false);
  checks.fail_if("handle-null", (handle != nullptr) ? true : false);
  struct Later* lp = nullptr;
  checks.fail_if("lp", (lp) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

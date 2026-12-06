// CHECKS: evaluations destroyed
#include "../coverage-checks.h"
// #2121, [basic.lookup.qual.general]/4 and [expr.prim.id.dtor]
// EXIT: 0
using Size = decltype(sizeof(0));
void* operator new(Size, void* address) noexcept { return address; }

int evaluations;
int destroyed;

struct Scope { using Scalar = int; };
using Left = int;
using Right = int;

namespace Objects {
struct Item {
  int value;
  ~Item() { destroyed = destroyed * 10 + value; }
};
using Alias = Item;
}

struct Storage {
  alignas(Objects::Item) unsigned char bytes[sizeof(Objects::Item)];
};

int* once(int& value) {
  ++evaluations;
  return &value;
}

template<class T> void destroy(T& value) { value.T::~T(); }
template<class T> void destroy_scalar(int* value) { value->Left::~T(); }
template<class T> void destroy_nested_scalar(int* value) { value->T::Scalar::~Scalar(); }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int first = 1;
  once(first)->Scope::Scalar::~Scalar();
  int second = 2;
  second.Left::~Right();
  int third = 3;
  destroy(third);
  int fourth = 4;
  destroy_scalar<int>(&fourth);
  int fifth = 5;
  destroy_nested_scalar<Scope>(&fifth);

  Storage storage{};
  auto* item = new (storage.bytes) Objects::Item{4};
  item->Objects::Alias::~Alias();
  item = new (storage.bytes) Objects::Item{5};
  destroy(*item);

  checks.check("evaluations", bool(evaluations == 1));
  checks.check("destroyed", bool(destroyed == 45));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

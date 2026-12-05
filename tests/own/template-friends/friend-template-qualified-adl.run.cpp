// [basic.lookup.argdep]/4 finds the friend. The call uses the defaults from
// its namespace's reachable declarations ([dcl.fct.default], [temp.param]).
// XFAIL: clang The qualified namespace friend template is absent from Clang's ADL result.
class Object;
namespace API {
  template<class T> int read(Object, int adjustment = 5);
}

class Object {
  template<class T> friend int API::read(Object, int);
  int value = 3;
};

namespace API {
  template<class T = int> int read(Object object, int adjustment) {
    return object.value + int(T(adjustment));
  }
}

int main() {
  if (read(Object{}) != 8) return 1;
  using API::read;
  return read(Object{}) - 8;
}

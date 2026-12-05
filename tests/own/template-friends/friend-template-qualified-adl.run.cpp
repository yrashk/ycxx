// [basic.lookup.argdep]/4, #1765.
// XFAIL: clang The qualified namespace friend template is absent from Clang's ADL result.
class Object;
namespace API {
  template<class T> int read(Object, T);
}

class Object {
  template<class T> friend int API::read(Object, T);
  int value = 3;
};

template<class T> int API::read(Object object, T) {
  return object.value;
}

int main() {
  return read(Object{}, 0) - 3;
}

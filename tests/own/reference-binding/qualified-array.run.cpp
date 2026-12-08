// [dcl.init.ref]/4-5, [conv.qual]: bind to the array's storage through qualified pointer elements.
using Array = int*[3];
using QualifiedArray = const int* const[3];

struct View {
  Array* array;
  operator Array&&() const { return static_cast<Array&&>(*array); }
};

int bind(QualifiedArray&& array) { return *array[0]; }
int bind(...) { return -1; }

int main() {
  int value = 42;
  Array array{&value, nullptr, nullptr};
  QualifiedArray&& xvalue = static_cast<Array&&>(array);
  const QualifiedArray& lvalue = array;
  QualifiedArray&& converted = View{&array};
  QualifiedArray&& prvalue = Array{&value, nullptr, nullptr};
  const void* address = &array[0];
  value = 43;
  return static_cast<const void*>(&xvalue[0]) != address ||
         static_cast<const void*>(&lvalue[0]) != address ||
         static_cast<const void*>(&converted[0]) != address || *prvalue[0] != 43 ||
         bind(static_cast<Array&&>(array)) != 43 || bind(Array{&value}) != 43;
}

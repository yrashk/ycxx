// [expr.prim.id.unqual], [dcl.type.simple]: a destructor name can name a pack-indexed type.
template<int I, class... T>
void destroy(void* object) {
  static_cast<T...[I]*>(object)->~T...[I]();
}

struct Item {
  int* count;
  ~Item() { ++*count; }
};
union Storage {
  Item item;
  Storage(int* count) noexcept : item{count} {}
  ~Storage() {}
};

int main() {
  int count = 0;
  Storage storage(&count);
  destroy<1, int, Item>(&storage.item);
  int scalar = 0;
  destroy<0, int, Item>(&scalar);
  return count == 1 ? 0 : 1;
}

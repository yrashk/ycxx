template<class... T>
void destroy(void* object) {
  static_cast<T...[0]*>(object)->~T...[1]();  //! error
}

struct Item { ~Item() {} };
template void destroy<Item, int>(void*);

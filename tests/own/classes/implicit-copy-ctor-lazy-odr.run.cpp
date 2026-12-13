// [class.copy.ctor]/12: an implicitly-declared non-trivial copy constructor is only implicitly
// defined when ODR-used. A struct holding a template container whose copy constructor is only
// valid for copyable elements must compile when never copied, while copyable structs whose
// implicit copy constructor IS ODR-used still synthesize and run properly.
template <class T>
struct VecLike {
  T* data = nullptr;
  VecLike() = default;
  VecLike(const VecLike&) {
    // Only valid if T is copy-constructible.
    T dummy(*data);
    (void)dummy;
  }
  VecLike(VecLike&&) = default;
};

struct MoveOnly {
  int id = 0;
  MoveOnly() = default;
  MoveOnly(const MoveOnly&) = delete;
  MoveOnly(MoveOnly&&) = default;
};

struct TzdbLike {
  VecLike<MoveOnly> zones;
};

struct CopyCounted {
  int val;
  constexpr CopyCounted(int v) : val(v) {}
  constexpr CopyCounted(const CopyCounted& o) : val(o.val + 10) {}
};

struct CopyableAggregate {
  CopyCounted c;
  int k;
};

constexpr int test_copy_const() {
  CopyableAggregate a{CopyCounted{5}, 3};
  CopyableAggregate b(a);
  return b.c.val == 15 && b.k == 3 ? 0 : 1;
}
static_assert(test_copy_const() == 0);

int main() {
  // TzdbLike is never copied: its implicit copy constructor is not ODR-used.
  TzdbLike db;
  if (db.zones.data != nullptr) return 1;

  // CopyableAggregate IS copied: its implicit copy constructor is synthesized lazily.
  CopyableAggregate a{CopyCounted{7}, 9};
  CopyableAggregate b(a);
  if (b.c.val != 17 || b.k != 9) return 2;

  return 0;
}

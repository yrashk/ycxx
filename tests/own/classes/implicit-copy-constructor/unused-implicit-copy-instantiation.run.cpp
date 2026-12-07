// [temp.inst]: a class template's unused copy constructor body need not be instantiated.
struct MoveOnly { MoveOnly(const MoveOnly&) = delete; };

template<class T>
struct Bucket {
  T value;
  Bucket(int value) : value{value} {}
  Bucket(const Bucket& other) : value(other.value) {}
};

struct Unused { Bucket<MoveOnly> bucket; };
struct Copyable { Bucket<int> bucket; };

int main() {
  Copyable original{42};
  Copyable copy(original);
  return copy.bucket.value == 42 ? 0 : 1;
}

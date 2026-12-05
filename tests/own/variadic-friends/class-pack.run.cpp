// [class.friend]/3, [temp.variadic]. Each expanded type gets private access.
// XFAIL: ycxx does not support variadic friend declarations (#259).
struct Reader;
struct Writer;

template<class... Friends>
class Vault {
  friend Friends...;
  int value = 20;
};

using SharedVault = Vault<Reader, Writer>;
struct Reader {
  static int read(const SharedVault& vault) { return vault.value; }
};
struct Writer {
  static void increment(SharedVault& vault) { ++vault.value; }
};

int main() {
  SharedVault vault;
  const int before = Reader::read(vault);
  Writer::increment(vault);
  return before != 20 || Reader::read(vault) != 21;
}

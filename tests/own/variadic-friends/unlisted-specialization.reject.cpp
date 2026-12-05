// [class.friend]/3, [class.access.general]. A listed specialization is a
// friend; another specialization of the same template has no private access.
// XFAIL: ycxx rejects the friend-pack syntax before checking private access (#259).
template<int Id> struct Reader;
template<class... Friends>
class Vault {
  friend Friends...;
  int value = 10;
};

using SharedVault = Vault<Reader<1>>;
template<> struct Reader<1> {
  static int read(const SharedVault& vault) { return vault.value; }
};
template<> struct Reader<2> {
  static int read(const SharedVault& vault) { return vault.value; }  //! error
};

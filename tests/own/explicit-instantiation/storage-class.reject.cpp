// #2394: an explicit instantiation shall not use a storage-class-specifier other than
// thread_local ([temp.explicit]/3). ycxx rejects it in every mode, as Clang does
// (docs/compatibility.toml: explicit-instantiation-storage-class).
// XFAIL: gcc GCC 16.2 accepts a storage class in an explicit instantiation declaration.
template <class C> int get(C c) { return int(c); }

extern template static int get<char>(char); //! error

int main() { return 0; }

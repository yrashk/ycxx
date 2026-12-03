// One definition each for the process (STB_GNU_UNIQUE in GCC's objects), whichever module uses it.
inline int& unique_counter() {
  static int count = 0;
  return count;
}
inline int unique_inline = 0;
template <class T> struct Unique { static inline int value = 0; };

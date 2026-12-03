using Row = unsigned char[1ULL << 32];

template <unsigned long long N>
struct DependentBound {
  Row data[N];  //! error
};
DependentBound<1ULL << 32>* p_n = nullptr;
static_assert(sizeof(DependentBound<1ULL << 32>) == 1);

struct Big {
  unsigned char bytes[1ULL << 32];
};

template <class T>
struct DependentSizeof {
  Row data[sizeof(T)];  //! error
};
static_assert(sizeof(DependentSizeof<Big>) == 1);

template <class T>
struct DependentElement {
  T data[1ULL << 32];  //! error
};
static_assert(sizeof(DependentElement<Row>) == 1);

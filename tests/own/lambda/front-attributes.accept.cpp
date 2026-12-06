// [expr.prim.lambda.general]/3: front attributes precede the lambda-declarator.
template<class T> concept Small = sizeof(T) == sizeof(char);

constexpr auto plain = [] [[nodiscard]] (int value) { return value; };
constexpr auto constrained = []<class T> requires Small<T> [[nodiscard]] (T value) { return value; };

static_assert(plain(3) == 3);
static_assert(constrained('a') == 'a');

template<class T> concept CallsConstrained = requires(T value) { constrained(value); };
static_assert(CallsConstrained<char>);
static_assert(!CallsConstrained<int>);

struct Convertible {
  operator int*() const;
};

constexpr auto pointer_constraint = []<class T> requires T::operator int* [[]] (T) {};
template<class T> concept CallsPointer = requires(T value) { pointer_constraint(value); };
static_assert(!CallsPointer<Convertible>);

struct Members {
  static constexpr auto lambda = []<class T> requires true [[nodiscard]] (T value) { return value; };
  static constexpr int next = 7;
};
static_assert(Members::lambda(2) == 2 && Members::next == 7);

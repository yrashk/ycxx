// GNU bit operation built-ins: int __builtin_ctzll(unsigned long long).
struct Operand {
    constexpr operator unsigned long long() const { return 1ULL << 44; }
};

constexpr int count_from_double(double value) { return __builtin_ctzll(value); }

static_assert(__is_same(decltype(__builtin_ctzll(1ULL)), int));
static_assert(__builtin_ctzll(1ULL) == 0);
static_assert(__builtin_ctzll(1ULL << 32) == 32);
static_assert(__builtin_ctzll(1ULL << 40) == 40);
static_assert(__builtin_ctzll(1ULL << 63) == 63);
static_assert(__builtin_ctzll(0xffff'0000'0000'0000ULL) == 48);
static_assert(__builtin_ctzll(-8) == 3);
static_assert(__builtin_ctzll(Operand{}) == 44);
static_assert(count_from_double(96.5) == 5);

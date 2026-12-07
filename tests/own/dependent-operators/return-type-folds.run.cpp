// [expr.prim.fold], [temp.arg.nontype], [temp.deduct.general]
template<class T> struct Width {
    static constexpr unsigned size() { return sizeof(T); }
};

template<unsigned N> struct Result {
    static constexpr unsigned size = N;
};

template<class... T>
[[gnu::noinline]] constexpr Result<(Width<T>::size() + ...)> sum(Width<T>...) {
    return {};
}

template<class... T>
[[gnu::noinline]] constexpr Result<(sizeof(T) + ... + 0)> right_sum(Width<T>...) {
    return {};
}

template<class... T>
[[gnu::noinline]] constexpr Result<(0 + ... + sizeof(T))> left_sum(Width<T>...) {
    return {};
}

template<class... T>
constexpr Result<(64u - ... - sizeof(T))> left_difference(Width<T>...) {
    return {};
}

template<class... T>
constexpr Result<(sizeof(T) - ... - 0u)> right_difference(Width<T>...) {
    return {};
}

template<class... T> concept CanSum = requires { sum<T...>(Width<T>{}...); };

static_assert(sum(Width<char>{}, Width<long>{}).size == sizeof(char) + sizeof(long));
static_assert(right_sum().size == 0 && left_sum().size == 0);
static_assert(right_sum(Width<char>{}, Width<long>{}).size == sizeof(char) + sizeof(long));
static_assert(left_sum(Width<char>{}, Width<long>{}).size == sizeof(char) + sizeof(long));
static_assert(left_difference(Width<long>{}, Width<char>{}).size == 64u - sizeof(long) - sizeof(char));
static_assert(right_difference(Width<long>{}, Width<char>{}).size == sizeof(long) - (sizeof(char) - 0u));
static_assert(CanSum<char>);
static_assert(!CanSum<>);

int main() {
    return sum(Width<char>{}, Width<long>{}).size == sizeof(char) + sizeof(long) ? 0 : 1;
}

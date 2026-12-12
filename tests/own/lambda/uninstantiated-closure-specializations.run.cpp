template<class F> struct Closure {
    F callback;
    constexpr Closure(F value) : callback(value) {}
    constexpr int call(int value) const { return callback(value); }
};

template<class F> constexpr Closure<F> bind(F callback) { return Closure<F>(callback); }

struct Transform {
    template<class F> requires requires { bind(F{}); }
    constexpr auto operator()(F callback) const noexcept(noexcept(bind(callback))) {
        return bind(callback);
    }
};

template<class T> int unused(T value) {
    return Transform{}([](auto&& input) { return int(input) + 1; }).call(int(value));
}

template<class F> constexpr int apply(F callback, int value) { return callback(value); }

struct TransformScalar {
    template<class F> requires requires { apply(F{}, 0); }
    constexpr int operator()(F callback, int value) const noexcept(noexcept(apply(callback, value))) {
        return apply(callback, value);
    }
};

template<class T> int used(T value) {
    return TransformScalar{}([](auto&& input) { return int(input) + 1; }, int(value));
}

int main() { return used(41) != 42; }

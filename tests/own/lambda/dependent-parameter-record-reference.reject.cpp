// [basic.def.odr], [expr.prim.lambda.capture]: binding a reference odr-uses the enclosing record.
struct Format { int width; };

template<class T>
int render(T value) {
    constexpr Format format{4};
    auto add_width = [](T input) {
        const int& width = format.width; //! error
        return static_cast<int>(input) + width;
    };
    return add_width(value);
}

int witness() { return render(1); }

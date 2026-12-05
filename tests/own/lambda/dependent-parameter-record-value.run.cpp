// [basic.def.odr], [expr.prim.lambda.capture]: reading the constant member by value needs no capture.
struct Format { int width; };

template<class T>
int render(T value) {
    constexpr Format format{4};
    auto add_width = [](T input) {
        int width = format.width;
        return static_cast<int>(input) + width;
    };
    return add_width(value);
}

int main() {
    if (render(1) != 5) return 1;
    if (render(-2L) != 2) return 2;
    return 0;
}

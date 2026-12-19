// [expr.assign], [over.ics.list]
struct View {
    int* data;
    unsigned count;
    constexpr View& operator=(const View&) noexcept = default;
};

constexpr bool reset(View& view, int* item) {
    view = View{item, 1};
    if (view.data != item || view.count != 1) return false;
    View& result = view = {};
    return &result == &view && view.data == nullptr && view.count == 0;
}

constexpr bool constant_reset() {
    int item = 42;
    View view{};
    return reset(view, &item);
}
static_assert(constant_reset());

int main(int argc, char**) {
    View view{};
    return reset(view, &argc) ? 0 : 1;
}

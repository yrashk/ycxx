// [over.match.list] forbids an explicit constructor selected by copy-list-initialization.
struct View {
    explicit View() = default;
    View& operator=(const View&) = default;
};

void reset(View& view) {
    view = {};  //! error
}

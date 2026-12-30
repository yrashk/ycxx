// N3096 6.3.2.1, 6.5.2.3p3 and 6.5.9. A qualified receiver supplies scalar values.
// EXIT: 0
struct View {
    unsigned count;
    const int *link;
};

const struct View view = {};

int main(void) {
    if (view.count != 0U)
        return 1;
    if (view.link == nullptr)
        return 0;
    return 2;
}

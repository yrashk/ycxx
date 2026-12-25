// N3096 6.2.7. Both declarations point to rows of const elements.
extern const int (*view)[1 + 2];
const int data[2][3] = {{2, 4, 6}, {1, 3, 5}};
const int (*view)[3] = data;
extern const int (*view)[3];

int main(void) {
    if (view[0][2] != 6) return 1;
    view = view + 1;
    return view[0][1] != 3;
}

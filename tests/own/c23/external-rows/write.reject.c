// N3096 6.5.16. A second subscript still selects a const element.
const int data[2][3] = {{1}, {2}};
void change(void) {
    data[1][2] = 3; //! error
}

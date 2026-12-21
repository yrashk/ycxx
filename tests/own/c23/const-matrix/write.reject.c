// N3096 6.5.16. The final subscript still designates a const element.
void change(void) {
    const int m[2][2] = {{1}, {2, 3}};
    m[1][0] = 4; //! error
}

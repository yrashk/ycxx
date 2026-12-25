// [expr.assign]. External linkage preserves const elements.
extern const int data[2][3];
void change() {
    data[1][2] = 3; //! error
}

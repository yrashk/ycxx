// [expr.assign]. External linkage does not permit writing a const element.
extern const int items[3];
void change() {
    items[1] = 0; //! error
}

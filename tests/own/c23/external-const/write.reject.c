// N3096 6.5.16. An element of this object is not a modifiable lvalue.
const int data[] = {1, 2};
void change(void) {
    data[1] = 9; //! error
}

// N3096 6.5.16. The selected element is const.
const int data[2][2] = {{1}, {2}};
const int (*p)[2] = data;
void change(void) {
    p[1][0] = 9; //! error
}

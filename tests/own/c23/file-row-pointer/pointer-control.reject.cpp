// [expr.assign]. The pointer itself is const.
int data[2][2];
int (*const p)[2] = data;
void change() {
    p = data; //! error
}

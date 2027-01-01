// [expr.assign] A const array element cannot be reassigned.
int second(int);
void bad() {
    int (*const local[2])(int) = {second, second};
    local[0] = second; //! error
}

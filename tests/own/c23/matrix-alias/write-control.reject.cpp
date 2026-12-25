// [expr.assign]. Const qualification of a matrix alias protects each element.
typedef int Grid[2][2];
const Grid data = {{1}, {2}};
void change() {
    data[0][1] = 3; //! error
}

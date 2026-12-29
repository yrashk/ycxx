// [class.copy.assign]. The const int array deletes implicit copy assignment.
struct Frame { int before; const int values[3]; int after; }; //! error[gcc]
int bad() {
    Frame dst = {};
    Frame src = {7};
    dst = src; //! error
    return 0;
}

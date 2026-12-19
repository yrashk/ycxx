// N3220 §§6.5.4.4p1, 6.7.11p23. Completion follows the entire initializer.
void invalid(void) {
    int data[] = {1, [sizeof data] = 7}; //! error@3:30
}
//! error[gcc]@3:23

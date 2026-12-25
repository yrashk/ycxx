// N3096 6.5.16. The array has const elements.
const int data[2] = {1, 2};
void change(void) {
    extern const int data[2];
    data[1] = 4; //! error
}

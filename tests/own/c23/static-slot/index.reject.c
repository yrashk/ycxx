// N3096 6.6. A static array does not make the runtime offset constant.
void check(int index) {
    static int data[3];
    static int *saved = data + index; //! error
}

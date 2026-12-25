// #2951: The builtin takes one object pointer.
void function();
void invalid(void* unknown, int* pointer) {
    __builtin_launder(1); //! error
    __builtin_launder(unknown); //! error
    __builtin_launder(&function); //! error
    __builtin_launder(); //! error
    __builtin_launder(pointer, pointer); //! error
}

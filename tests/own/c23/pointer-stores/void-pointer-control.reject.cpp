// [conv.ptr]. C++ does not implicitly convert the void pointer to int pointer.
// FLAGS: -pedantic-errors
int check() {
    int *p = ((void *)0); //! error
    return 0;
}

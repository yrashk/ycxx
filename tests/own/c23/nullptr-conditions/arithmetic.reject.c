// N3096 6.5.6. The scalar type of nullptr is neither arithmetic nor a pointer.
int add(void) {
    return nullptr + 1; //! error
}

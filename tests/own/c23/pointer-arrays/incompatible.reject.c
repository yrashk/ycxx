// N3096 6.7.10. An ordinary string supplies a pointer to char.
void check(void) {
    int *slots[1] = {"ab"}; //! error
}

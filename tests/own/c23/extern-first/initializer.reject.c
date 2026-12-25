// N3096 6.7.10. The first block declaration cannot define the linked object.
void declare(void) {
    extern int value = 3; //! error
}

// N3096 6.2.1. The block declaration is out of scope here.
int check(void) {
    {
        extern int data[2];
    }
    return data[0]; //! error:12
}
int data[2];

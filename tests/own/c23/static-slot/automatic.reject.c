// N3096 6.2.1 and 6.6. An automatic array hides the static array.
void check(void) {
    static int data[3];
    {
        int data[3];
        static int *saved = &data[1]; //! error
    }
}

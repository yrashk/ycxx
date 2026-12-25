// N3096 6.2.1 and 6.6. The parameter hides the file object.
int target;
void check(int target) {
    static int *p = &target; //! error
}

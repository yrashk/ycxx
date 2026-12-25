// N3096 6.2.1. A typedef name hides the outer object in the ordinary name space.
int target;
void check(void) {
    typedef int target;
    static int *p = &target; //! error
}

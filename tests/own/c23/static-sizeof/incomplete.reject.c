// N3096 6.5.3.4. A later definition cannot complete the operand at this point.
extern int data[];
void check(void) {
    static int n = sizeof data; //! error
}
int data[3];

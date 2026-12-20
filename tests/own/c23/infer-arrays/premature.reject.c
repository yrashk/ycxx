// N3096 6.5.3.4p1 and 6.7.10p23. Completion does not apply retroactively.
extern int data[];
unsigned long bytes(void) {
    return sizeof data; //! error:19
}
int data[] = {3, 7};

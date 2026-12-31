// N3096 6.7 and 6.7.8p3. The alias still denotes an incomplete type here.
typedef struct Pending Pending;
int bad(void) {
    Pending item; //! error:13
    return 0;
}
struct Pending { int value; };

// N3096 §§6.2.7p4, 6.5.3.4p1. A later bound cannot complete an earlier use.
extern int rows[];
int early(void) {
    return sizeof rows; //! error@4:19
}
extern int rows[4];

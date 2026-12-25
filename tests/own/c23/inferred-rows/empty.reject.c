// N3096 6.7.10. Empty initialization cannot complete an unknown bound.
// FLAGS: -pedantic-errors
int data[][2] = {}; //! error

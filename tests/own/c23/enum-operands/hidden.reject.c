// N3096 6.2.1 and 6.5.2.2. The pointer parameter hides the integer constant.
enum { Mode = -7 };
int observe(int);
int check(int *Mode) {
    return observe(Mode); //! error:20
}

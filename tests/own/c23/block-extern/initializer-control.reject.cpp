// [dcl.stc]. A block-scope extern declaration cannot have an initializer.
int value;
void check() {
    extern int value = 3; //! error
}

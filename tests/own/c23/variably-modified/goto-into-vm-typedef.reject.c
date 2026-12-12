void jump_into_row(int width) {
    goto inside; //! error
    typedef int Row[width];
inside:
    ;
}

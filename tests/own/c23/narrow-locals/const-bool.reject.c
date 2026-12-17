// N3220 6.3.2.1p1 and 6.5.17.1p2.
int check(int input) {
    const _Bool flag = input;
    flag = false; //! error
    return flag;
}

// [stmt.return]. C linkage does not permit an explicit bare return here.
extern "C" int update(int *p) {
    ++*p;
    return; //! error
}

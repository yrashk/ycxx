// [expr.ass]. The second destination is const.
struct Frozen { unsigned long wide; const unsigned int small; };
int bad(Frozen *p) {
    p->wide = p->small = 0; //! error
    return 0;
}

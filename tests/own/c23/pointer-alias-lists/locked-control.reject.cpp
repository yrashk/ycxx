// [expr.ass] and [dcl.typedef]. The second pointer is also const.
typedef int (*Hook)(int);
struct Fixed { Hook const first, spare; };
int alpha(int);
int update(struct Fixed *p) {
    p->spare = alpha; //! error
    return 0;
}

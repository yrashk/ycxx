// N3096 6.3.2.1 and 6.5.16. The second callback pointer is also const.
typedef int (*Hook)(int);
struct Fixed { Hook const first, spare; };
int alpha(int);
int update(struct Fixed *p) {
    p->spare = alpha;
    return 0;
}
//! error[ycxx]@6:8
//! error[gcc]@6:14
//! error[clang]@6:14

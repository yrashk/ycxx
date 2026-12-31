// N3096 6.5.2.5 and 6.7.10. The literal requires a complete structure.
struct Pending;
int inspect_pending(struct Pending *);
int bad(void) {
    return inspect_pending(&(struct Pending){});
}
//! error[ycxx]@5:37
//! error[gcc]@5:45
//! error[clang]@5:29

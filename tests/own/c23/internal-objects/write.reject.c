// N3096 §6.5.16p2. The inherited declaration still names a const object.
static const int limit = 10;
extern const int limit;
void update(void) {
    limit = 11;
}
//! error[gcc]@5:11
//! error[clang]@5:11
//! error[ycxx]@5:5

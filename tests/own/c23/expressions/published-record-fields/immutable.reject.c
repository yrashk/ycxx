// N3096 6.5.2.3p3 and 6.5.16p2. The selected member inherits const.
struct Record { int count; };
const struct Record state = {};
void update(void) {
    state.count = 3; //! error
}

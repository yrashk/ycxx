// [expr.ref], [expr.assign] A non-mutable member of a const object cannot be assigned.
struct Record { int count; };
const Record state = {};
void update() {
    state.count = 3; //! error
}

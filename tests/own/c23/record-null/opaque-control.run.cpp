// [expr.eq], [conv.ptr] and [conv.integral]. The comparison converts from bool to int.
typedef struct Pending Ticket;
int missing(const Ticket *p) { return ((nullptr) == (p)); }
int main() {
    if (missing(0) != 1) return 1;
    return missing(nullptr) != 1;
}

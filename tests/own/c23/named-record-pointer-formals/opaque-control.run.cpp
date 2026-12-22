// EXIT: 29
// [dcl.typedef], [dcl.fct] and [conv.lval]. Top-level const drops on the pointer read.
typedef struct Pending Ticket;
typedef const struct Pending *View;
int observe(int code, View slot) { return code; }
int relay(int code, Ticket const *const slot) { return observe(code, slot); }
int main() { return relay(29, nullptr); }

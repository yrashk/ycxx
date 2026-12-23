// EXIT: 29
// N3096 6.7.6.1, 6.7.8p3 and 6.9.1. The pointer is complete even though its target is not.
typedef struct Pending Ticket;
typedef const struct Pending *View;
int observe(int code, View slot) { return code; }
int relay(int code, Ticket const *const slot) { return observe(code, slot); }
int main(void) { return relay(29, nullptr); }

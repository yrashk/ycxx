// [basic.lookup.elab]. Type-only lookup skips the nearer object.
typedef struct Ticket { int code; } Ticket;
namespace client {
int Ticket;
::Ticket *identity(struct Ticket *p) { return p; }
}

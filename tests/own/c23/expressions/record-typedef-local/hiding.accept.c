// N3220 6.2.1, 6.2.3 and 6.7.9. The local hides the typedef while the tag stays visible.
typedef struct Ticket Ticket;
typedef Ticket Pass;

int preserve(int n)
{
    Pass *Ticket;
    const struct Ticket *volatile next;
    return n;
}

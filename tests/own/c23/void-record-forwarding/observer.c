// N3096 6.2.7 and 6.5.9. Compare full pointers, including two distinct equal-valued nodes.
struct Ticket { int number; };
struct Node { int value; };

void relay_ticket(const struct Ticket *);
void reverse_pair(struct Node *, struct Node *);

static int ticket_calls;
static int pair_calls;
static const struct Ticket *seen_ticket;
static const struct Node *seen_second;
static struct Node *seen_first;

void observe_ticket(const struct Ticket *ticket) {
    ++ticket_calls;
    seen_ticket = ticket;
}

void observe_pair(const struct Node *second, struct Node *first) {
    ++pair_calls;
    seen_second = second;
    seen_first = first;
}

int main(void) {
    struct Ticket ticket = { 13 };
    struct Node left = { 7 };
    struct Node right = { 7 };

    relay_ticket(&ticket);
    if (ticket_calls != 1 || seen_ticket != &ticket) return 1;
    relay_ticket(nullptr);
    if (ticket_calls != 2 || seen_ticket != nullptr) return 2;

    reverse_pair(&left, &right);
    if (pair_calls != 1 || seen_first != &left || seen_second != &right) return 3;
    reverse_pair(nullptr, &left);
    if (pair_calls != 2 || seen_first != nullptr || seen_second != &left) return 4;
    reverse_pair(&right, nullptr);
    if (pair_calls != 3 || seen_first != &right || seen_second != nullptr) return 5;
    return ticket_calls != 2;
}

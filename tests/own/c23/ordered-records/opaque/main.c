// N3096 6.2.7 and 6.7.2.3. The relay needs only a pointer to the incomplete type.
struct Ticket;
int inspect(struct Ticket *);
int issue(int);

int relay(struct Ticket *p)
{
    return inspect(p);
}

int main(void)
{
    if (issue(19) != 26) return 1;
    return issue(-37) != -30;
}

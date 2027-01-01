// N3096 6.5.3.4. sizeof still needs the complete pointed-to type.
struct Packet;
void *request(unsigned long);
int bad(void)
{
    struct Packet *p = request(sizeof(*p));
    return p != 0;
}
//! error@6:38

// N3096 6.5.3.2 and 6.5.16.1, [expr.unary.op], [class.union].
int main(void)
{
    union {
        int single;
        struct { int key; double amount; } line;
    } packet;
    packet.line.key = 31;
    packet.line.amount = 1.25;
    double *slot = &packet.line.amount;
    if (*slot != 1.25) return 1;
    *slot = 7.5;
    if (packet.line.key != 31) return 2;
    return packet.line.amount != 7.5;
}

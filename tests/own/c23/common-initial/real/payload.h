// N3096 6.5.2.3, 6.5.9 and 6.5.16.1, [expr.ref], [expr.eq], [expr.ass].
struct Entry { int key; double score; int next; };

int main(void)
{
    struct Entry item;
    item.key = 17;
    item.next = 29;
    item.score = 4.25;
    if (item.score != 4.25) return 1;
    if (item.score == 4.0) return 2;
    item.score = 8;
    if (item.key != 17) return 3;
    if (item.next != 29) return 4;
    if (item.score == 8.0) return 0;
    return 5;
}

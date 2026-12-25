// N3096 6.7.8. Grouped and ungrouped declarators introduce equivalent typedefs.
typedef int (Item), (*Cursor), (Pair)[2];
typedef int Item, *Cursor, Pair[2];

int main(void) {
    typedef Item ((Value)), (*(Handle)), ((Row))[sizeof(Pair) / sizeof(Item)];
    Pair first = {3, 5};
    Row second = {};
    Cursor p = first;
    Handle q = second;
    Value sum = p[0] + p[1];
    q[1] = sum;
    return sizeof first != sizeof second || second[0] || second[1] != 8;
}

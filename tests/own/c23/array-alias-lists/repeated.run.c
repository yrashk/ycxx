// N3096 6.7 and 6.7.8. Equivalent declarations denote the same non-variable type.
typedef unsigned int Cell, Row[2 + 1];
typedef unsigned Row[3], *Cursor;
int main(void) {
    typedef Cell Pair[2], Word;
    typedef Word Pair[1 + 1];
    Pair source = {3, 9};
    Row data = {};
    Cursor p = data;
    p[2] = source[1];
    return data[0] || data[1] || data[2] != 9;
}

// PEER: observer.cpp
// N3096 6.2.2 and 6.6. Export a pointer initialized by matrix conversion.
int table[2][2] = {{11, 13}, {17, 19}};
int (*cursor)[2] = table;
int advance(void);

int main(void) {
    if (advance() != 13) return 1;
    return cursor[0][0] != 17 || table[1][1] != 23;
}

// PEER: observer.cpp
// N3096 6.7.6.2. A typed row has the same layout in both units.
typedef int Row[2];
Row data[3] = {{1}, {2, 3}, {5, 7}};
int update(void);

int main(void) {
    if (update() != 7) return 1;
    return data[1][0] != 11 || data[0][1] != 0;
}

// N3220 6.3.2.1p1 and 6.5.17.1p2. The second assignment targets a const member.
typedef struct Row { int rank; const unsigned int seal; } Entry;
int change(Entry *row) {
    row->rank = 1;
    row->seal = 2;
    return 0;
}
//! error[ycxx]@5:10
//! error[gcc]@5:15
//! error[clang]@5:15

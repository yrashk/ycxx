// N3220 6.7.3.2p11 and 6.7.7.3p2. A variable cannot supply a fixed member bound.
int count;
struct Row {
    int items[count];
};
//! error[gcc]@4:9
//! error[clang]@4:9
//! error[ycxx]@4:15

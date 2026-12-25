// N3220 6.7.3.2p3 and 6.7.9p3. An alias cannot make its own containing type complete.
typedef struct Node Link;
struct Node {
    Link child;
};
//! error[gcc]@4:10
//! error[clang]@4:10
//! error[ycxx]@4:5

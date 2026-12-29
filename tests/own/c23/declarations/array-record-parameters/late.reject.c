// N3096 6.7.6.3. The definition requires a complete parameter type here.
typedef struct Block Block;
int read_block(Block value) { return 0; }
struct Block { int lane[6]; };
//! error[ycxx]@3:16
//! error[gcc]@3:22
//! error[clang]@3:22

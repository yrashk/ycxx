// N3096 6.7.2.1. A later definition cannot complete an earlier by-value member.
typedef struct Page Page;
struct Cache {
    Page *entry;
    Page fallback;
};
struct Page { int code; };
//! error[gcc]@5:10
//! error[clang]@5:10
//! error[ycxx]@5:5

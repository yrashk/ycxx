typedef int (*ReviewFn)(int);

typedef struct ReviewTable {
    int marker;
    ReviewFn first;
    ReviewFn const second;
    void *payload;
} ReviewTable;

typedef ReviewTable *Table;
typedef const ReviewTable *ReadTable;

// N3096 6.7.6.1 and 6.7.6.2. The array contains three pointers.
typedef struct Page Page;
struct Cache {
    Page *volatile entries[3];
    int used;
};

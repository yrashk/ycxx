struct Entry { int key; int count; };

int inspect(struct Entry *fixed, unsigned long fixed_bytes,
            struct Entry *inferred, unsigned long inferred_bytes);
int automatic_rows(int n);
int static_rows(void);

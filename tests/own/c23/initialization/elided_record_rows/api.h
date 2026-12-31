struct Span { int low; int high; int step; };

int observe(struct Span *rows, unsigned long bytes);
int automatic_rows(int n);
int static_rows(void);

// N3220 6.7.3.4p1 and 6.7.9p3. Both member declarations give the same qualified type.
typedef struct Page { int count; } Sheet;
struct Book { const Sheet volatile cover; };
struct Book { volatile const struct Page cover; };

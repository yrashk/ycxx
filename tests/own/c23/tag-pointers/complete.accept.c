// N3220 6.7.3.4p13 and 6.7.9p3. Both typedefs refer to the existing complete type.
struct Page { int number; };
typedef struct Page *PageRef;
typedef struct Page *PageRef;

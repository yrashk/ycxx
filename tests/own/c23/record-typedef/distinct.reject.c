// N3096 6.7.2.3 and 6.7.8. Identical member lists still define distinct types.
typedef struct { int value; } Entry;
typedef struct { int value; } Entry; //! error:31

// N3096 6.5.2.5 and 6.7.8. The same typedef denotes the unnamed complete structure.
typedef struct { int value; } T;
T *p = &(T){7};

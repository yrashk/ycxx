// N3220 6.7.3.4p1,4 and 6.7.9p3. The typedef and builtin spellings name the same type.
typedef int Sample;
struct Signal {
    Sample baseline;
    Sample values[3];
    Sample *next;
};
struct Signal {
    int baseline;
    int values[3];
    int *next;
};

// N3220 6.7.9p3. The intermediate typedef preserves the record type.
typedef struct { int count; } Batch;
typedef Batch Group;
typedef Group *Handle;
typedef Batch *Handle;

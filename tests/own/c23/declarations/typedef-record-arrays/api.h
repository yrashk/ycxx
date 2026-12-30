typedef struct Slot { int code; int count; } Slot;
typedef Slot Entry;
typedef struct { int code; int count; } Bucket;
typedef Bucket Bin;

int inspect(struct Slot *fixed, Bucket *inferred, Bucket *selected, Bin *empty);
int fill(int i);

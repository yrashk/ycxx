struct Slot { char mark; long value; };
typedef struct Slot Slot;
typedef union { struct Slot repeat; Slot repeat; } Bucket;
//! error@3:42

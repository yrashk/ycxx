// [class.mem.general]. The class must be complete at the member declaration.
struct Slot;
typedef union {
    Slot field; //! error
    unsigned char bytes[17];
} Bucket;

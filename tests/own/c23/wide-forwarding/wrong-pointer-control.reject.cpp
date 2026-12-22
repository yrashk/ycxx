// [expr.call] and [conv.ptr]. Two opaque class pointer types are distinct.
typedef struct Source *SourceRef;
typedef struct Destination *DestinationRef;
unsigned long copy_count(DestinationRef, unsigned long);
unsigned long relay(SourceRef source, unsigned long count) {
    return copy_count(source, count); //! error
}

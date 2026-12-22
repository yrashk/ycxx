// N3096 6.5.2.2p2 and 6.5.16.1p1. The pointer conversion would discard pointee const.
typedef const struct Stream *View;
unsigned long limit(struct Stream *, unsigned long);
unsigned long relay(View stream, unsigned long count) {
    return limit(stream, count); //! error:18
}

// N3220 6.7.1p4 and 6.7.7.2p2. The referenced structure loses const.
typedef const struct Port *Slot;
typedef struct Port *Slot; //! error:22

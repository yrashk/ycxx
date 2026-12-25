// N3220 6.7.1p4 and 6.7.7.2p2. The typedef must retain the pointer qualifier.
typedef struct Port *volatile Slot;
typedef struct Port *Slot; //! error:22

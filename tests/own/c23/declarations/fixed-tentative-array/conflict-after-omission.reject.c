// N3096 §§6.7p4, 6.7.6.2p6. An intervening omission preserves the first bound.
int values[4];
extern int values[];
int values[5]; //! error@4:5

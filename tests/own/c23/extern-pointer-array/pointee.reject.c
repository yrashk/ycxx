// N3096 6.2.7. The pointed-to types disagree in qualification.
extern const int *slots[2];
extern int *slots[2]; //! error:13

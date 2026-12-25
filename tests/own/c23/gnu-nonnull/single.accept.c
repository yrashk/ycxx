// N3220 4p6 and 6.7.7.4p14. The GNU suffix does not change the prototype.
int open_slot(int, void *);
int open_slot(int index, void *context) __attribute__((__nonnull__(2)));

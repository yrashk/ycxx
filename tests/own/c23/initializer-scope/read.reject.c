// N3096 6.7.10p5. An ordinary writable object cannot supply a constant value.
int source = 17;
int copy = source; //! error:12

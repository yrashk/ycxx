// N3096 6.7.10. The initializer cannot exceed the inherited bound.
extern const int items[2];
const int items[] = {1, 2, 3}; //! error

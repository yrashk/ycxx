// N3096 6.9. Two empty initializers still define the same object twice.
int *saved = {};
int *saved = {}; //! error

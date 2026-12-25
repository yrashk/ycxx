// N3096 6.7.10. The prior bound still limits the initializer.
static const int row[2];
static const int row[] = {1, 2, 3}; //! error

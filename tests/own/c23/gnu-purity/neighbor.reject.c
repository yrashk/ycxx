// N3220 4p6. The adjacent GNU nonnull attribute still requires its final index.
int inspect(const int *) __attribute__((pure, nonnull(1,))); //! error:57

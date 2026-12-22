// N3220 4p6. The neighboring GNU nonnull attribute still requires its final index.
int inspect(const int *) __attribute__((warn_unused_result, nonnull(1,))); //! error:71

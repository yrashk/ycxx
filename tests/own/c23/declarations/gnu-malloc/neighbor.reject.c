// The adjacent GNU nonnull contract is missing its last index.
extern char *copy_text(const char *) __attribute__((malloc, nonnull(1,))); //! error:71

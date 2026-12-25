// N3220 4p6. A trailing comma leaves an empty argument in the GNU list.
int use(int *) __attribute__((nonnull(1,))); //! error:41

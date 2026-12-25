// Both pinned GNU-compatible peers reject this nonempty GNU attribute argument.
extern int inspect_measure(int key)
    __attribute__((__warn_unused_result__(42))); //! error

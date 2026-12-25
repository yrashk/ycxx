// GNU Common Function Attributes, warn_unused_result.
extern int read_delta(int index) __attribute__((warn_unused_result));
extern int read_height(int index) __attribute__((warn_unused_result()));
extern int read_offset(int index) __attribute__((__warn_unused_result__));
extern int read_span(int index) __attribute__((__warn_unused_result__()));

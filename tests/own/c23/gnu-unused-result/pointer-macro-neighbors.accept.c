// Specialize the direct declaration path without system headers.
typedef __SIZE_TYPE__ Extent;
#define STABLE_CALL __attribute__((__nothrow__))
#define REPORT_RESULT __attribute__((__warn_unused_result__()))

extern void *resize_region(void *base, Extent length) STABLE_CALL REPORT_RESULT;
extern int rank_region(const int *items)
    __attribute__((warn_unused_result, __pure__));
extern void *resize_region(void *base, Extent length);
extern int rank_region(const int *items);

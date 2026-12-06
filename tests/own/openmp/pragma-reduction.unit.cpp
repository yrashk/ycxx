#ifdef _OPENMP
#error Experimental OpenMP must leave _OPENMP undefined
#endif

#define ACCUMULATOR total
#define STATIC_SCHEDULE static
#define PARALLEL_SUM _Pragma("omp parallel for schedule(STATIC_SCHEDULE) reduction(+:ACCUMULATOR)")

int pragma_reduction(int bound) {
    int total = 17;
    PARALLEL_SUM
    for (int i = 0; i < bound; ++i) {
        // The reduction copy starts at zero even when the original is nonzero.
        total += total + 5;
    }
    return total;
}

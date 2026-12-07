// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// MATCH: conflicting firstprivate data-sharing list entries

void conflicting_clauses(int value) {
#pragma omp sections private(value) firstprivate(value) //! error
    {
#pragma omp section
        { value = 8; }
    }
}

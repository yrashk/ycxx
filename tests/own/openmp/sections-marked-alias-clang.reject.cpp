// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// MATCH: undefined|undeclared|not declared

void isolated_marked_using(int& result) noexcept {
#pragma omp parallel
    {
#pragma omp sections
        {
#pragma omp section
            using Marked = int;
#pragma omp section
            result = Marked(12); //! error
        }
    }
}

void isolated_marked_typedef(int& result) noexcept {
#pragma omp parallel sections
    {
#pragma omp section
        typedef int Marked;
#pragma omp section
        result = Marked(19); //! error
    }
}

// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void zero_threads() {
#pragma omp parallel num_threads(0) //! error
    {}
}

void nonliteral_thread_count(int count) {
#pragma omp parallel num_threads(count) //! error
    {}
}

void duplicate_thread_count() {
#pragma omp parallel num_threads(2) num_threads(3) //! error
    {}
}

void worksharing_clause() {
#pragma omp parallel schedule(static) //! error
    {}
}

void missing_associated_statement() { _Pragma("omp parallel num_threads(1)") } //! error

void lexical_nesting() {
#pragma omp parallel num_threads(1)
    {
#pragma omp parallel num_threads(1) //! error
        {}
    }
}

void escaping_return() {
#pragma omp parallel num_threads(1)
    {
        return; //! error
    }
}

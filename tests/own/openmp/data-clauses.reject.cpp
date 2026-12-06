// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void conflicting_attributes() {
    int value = 0;
#pragma omp parallel shared(value) private(value) //! error
    {}
}

void unknown_variable() {
#pragma omp parallel private(missing) //! error
    {}
}

void nonvariable();

void function_as_list_item() {
#pragma omp parallel shared(nonvariable) //! error
    {}
}

void empty_list() {
#pragma omp parallel shared() //! error
    {}
}

void trailing_comma() {
    int value = 0;
#pragma omp parallel private(value,) //! error
    {}
}

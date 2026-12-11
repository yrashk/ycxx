void generate(int& value) noexcept {
#pragma omp task final shared(value) //! error
    {
        value = 13;
    }
#pragma omp taskwait
}

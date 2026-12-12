void isolated_leading_using(int& result) noexcept {
#pragma omp parallel
    {
#pragma omp sections
        {
            using Leading = int;
#pragma omp section
            result = Leading(12); //! error
        }
    }
}

void isolated_leading_typedef(int& result) noexcept {
#pragma omp parallel sections
    {
        typedef int Leading;
#pragma omp section
        result = Leading(19); //! error
    }
}

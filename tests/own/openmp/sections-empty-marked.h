void consecutive_sections(int* value) noexcept {
#pragma omp parallel
    {
#pragma omp sections
        {
#pragma omp section //! error
#pragma omp section
            *value = 41;
        }
    }
}

void trailing_section(int* value) noexcept {
#pragma omp parallel
    {
#pragma omp sections
        {
            *value = 47;
#pragma omp section //! error
        }
    }
}

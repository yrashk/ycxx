inline bool repeated_sections_item() {
    int input = 71;
    int result = 0;
#pragma omp parallel
    {
#pragma omp sections firstprivate(input, input) //! error
        {
#pragma omp section
            {
                result = input;
                input = 83;
            }
        }
    }
    return input == 71 && result == 71;
}

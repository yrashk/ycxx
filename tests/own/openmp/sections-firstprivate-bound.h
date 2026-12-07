#include <omp.h>

inline bool independent_sections_copies() {
    int input = 23;
    bool used_outer = false;
    bool used_implicit_task = false;
#pragma omp parallel num_threads(1) firstprivate(input)
    {
        input = 37;
        int per_task = 41;
#pragma omp sections firstprivate(input, per_task) //! error
        {
#pragma omp section
            {
                used_outer = input == 37;
                used_implicit_task = per_task == 41;
                input = 78;
                per_task = 81;
            }
        }
        used_outer = used_outer && input == 37;
        used_implicit_task = used_implicit_task && per_task == 41;
    }
    return used_outer && used_implicit_task && input == 23;
}

inline bool orphaned_sections_copy() {
    int input = 59;
    int result = 0;
#pragma omp sections firstprivate(input) //! error
    {
#pragma omp section
        {
            result = input;
            input = 82;
        }
    }
    return result == 59 && input == 59;
}

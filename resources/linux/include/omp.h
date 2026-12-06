#ifndef __YCXX_OMP_H
#define __YCXX_OMP_H

#ifdef __cplusplus
extern "C" {
#define __YCXX_OMP_NOTHROW noexcept
#else
#define __YCXX_OMP_NOTHROW
#endif

int omp_get_thread_num(void) __YCXX_OMP_NOTHROW;
int omp_get_num_threads(void) __YCXX_OMP_NOTHROW;
int omp_get_level(void) __YCXX_OMP_NOTHROW;
int omp_get_active_level(void) __YCXX_OMP_NOTHROW;
int omp_in_parallel(void) __YCXX_OMP_NOTHROW;

#undef __YCXX_OMP_NOTHROW
#ifdef __cplusplus
}
#endif

#endif

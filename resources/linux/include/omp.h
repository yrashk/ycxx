#ifndef __YCXX_OMP_H
#define __YCXX_OMP_H

#ifdef __cplusplus
extern "C" {
#define __YCXX_OMP_NOTHROW noexcept
#else
#define __YCXX_OMP_NOTHROW
#endif

typedef enum omp_sync_hint_t {
    omp_sync_hint_none = 0x0,
    omp_sync_hint_uncontended = 0x1,
    omp_sync_hint_contended = 0x2,
    omp_sync_hint_nonspeculative = 0x4,
    omp_sync_hint_speculative = 0x8
} omp_sync_hint_t;

typedef omp_sync_hint_t omp_lock_hint_t;

typedef struct __ycxx_omp_simple_lock* omp_lock_t;

int omp_get_thread_num(void) __YCXX_OMP_NOTHROW;
int omp_get_num_threads(void) __YCXX_OMP_NOTHROW;
int omp_get_team_num(void) __YCXX_OMP_NOTHROW;
int omp_get_num_teams(void) __YCXX_OMP_NOTHROW;
int omp_get_max_teams(void) __YCXX_OMP_NOTHROW;
void omp_set_num_teams(int num_teams) __YCXX_OMP_NOTHROW;
int omp_get_level(void) __YCXX_OMP_NOTHROW;
int omp_get_active_level(void) __YCXX_OMP_NOTHROW;
int omp_in_parallel(void) __YCXX_OMP_NOTHROW;
int omp_in_explicit_task(void) __YCXX_OMP_NOTHROW;
int omp_in_final(void) __YCXX_OMP_NOTHROW;
void omp_set_num_threads(int num_threads) __YCXX_OMP_NOTHROW;
int omp_get_max_threads(void) __YCXX_OMP_NOTHROW;
void omp_set_max_active_levels(int max_levels) __YCXX_OMP_NOTHROW;
int omp_get_max_active_levels(void) __YCXX_OMP_NOTHROW;
int omp_get_supported_active_levels(void) __YCXX_OMP_NOTHROW;
int omp_get_thread_limit(void) __YCXX_OMP_NOTHROW;
void omp_set_dynamic(int dynamic_threads) __YCXX_OMP_NOTHROW;
int omp_get_dynamic(void) __YCXX_OMP_NOTHROW;
double omp_get_wtime(void) __YCXX_OMP_NOTHROW;
double omp_get_wtick(void) __YCXX_OMP_NOTHROW;
void omp_init_lock(omp_lock_t* lock) __YCXX_OMP_NOTHROW;
void omp_init_lock_with_hint(omp_lock_t* lock, omp_sync_hint_t hint) __YCXX_OMP_NOTHROW;
void omp_destroy_lock(omp_lock_t* lock) __YCXX_OMP_NOTHROW;
void omp_set_lock(omp_lock_t* lock) __YCXX_OMP_NOTHROW;
void omp_unset_lock(omp_lock_t* lock) __YCXX_OMP_NOTHROW;
int omp_test_lock(omp_lock_t* lock) __YCXX_OMP_NOTHROW;

#undef __YCXX_OMP_NOTHROW
#ifdef __cplusplus
}
#endif

#endif

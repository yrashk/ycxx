#ifndef __YCXX_OMP_H
#define __YCXX_OMP_H

#ifdef __cplusplus
extern "C" {
#define __YCXX_OMP_NOTHROW noexcept
#define __YCXX_OMP_ALLOCATOR_DEFAULT = omp_null_allocator
#else
#define __YCXX_OMP_NOTHROW
#define __YCXX_OMP_ALLOCATOR_DEFAULT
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
typedef struct __ycxx_omp_nest_lock* omp_nest_lock_t;

typedef enum omp_allocator_handle_t {
    omp_null_allocator = 0,
    omp_default_mem_alloc = 1,
    omp_large_cap_mem_alloc = 2,
    omp_const_mem_alloc = 3,
    omp_high_bw_mem_alloc = 4,
    omp_low_lat_mem_alloc = 5,
    omp_cgroup_mem_alloc = 6,
    omp_pteam_mem_alloc = 7,
    omp_thread_mem_alloc = 8
} omp_allocator_handle_t;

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
#if defined(__YCXX_OPENMP_CLANG_COMPAT__)
void omp_set_nested(int nested) __YCXX_OMP_NOTHROW __asm__("__ycxx_omp_set_nested_clang_v1");
#elif defined(__YCXX_OPENMP_GCC_COMPAT__)
void omp_set_nested(int nested) __YCXX_OMP_NOTHROW __asm__("__ycxx_omp_set_nested_gcc_v1");
#endif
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

#ifdef __YCXX_OPENMP_CLANG_COMPAT__
#define __YCXX_OMP_NEST_INIT(name) __asm__(name)
#else
#define __YCXX_OMP_NEST_INIT(name)
#endif
void omp_init_nest_lock(omp_nest_lock_t* lock) __YCXX_OMP_NOTHROW
    __YCXX_OMP_NEST_INIT("__ycxx_omp_init_nest_lock_clang_v1");
void omp_init_nest_lock_with_hint(omp_nest_lock_t* lock, omp_sync_hint_t hint) __YCXX_OMP_NOTHROW
    __YCXX_OMP_NEST_INIT("__ycxx_omp_init_nest_lock_hint_clang_v1");
#undef __YCXX_OMP_NEST_INIT

void omp_destroy_nest_lock(omp_nest_lock_t* lock) __YCXX_OMP_NOTHROW;
void omp_set_nest_lock(omp_nest_lock_t* lock) __YCXX_OMP_NOTHROW;
void omp_unset_nest_lock(omp_nest_lock_t* lock) __YCXX_OMP_NOTHROW;
int omp_test_nest_lock(omp_nest_lock_t* lock) __YCXX_OMP_NOTHROW;

void* omp_alloc(__SIZE_TYPE__ size,
                omp_allocator_handle_t allocator __YCXX_OMP_ALLOCATOR_DEFAULT) __YCXX_OMP_NOTHROW;
void* omp_calloc(__SIZE_TYPE__ count, __SIZE_TYPE__ size,
                 omp_allocator_handle_t allocator __YCXX_OMP_ALLOCATOR_DEFAULT) __YCXX_OMP_NOTHROW;
void* omp_aligned_alloc(__SIZE_TYPE__ alignment, __SIZE_TYPE__ size,
                       omp_allocator_handle_t allocator __YCXX_OMP_ALLOCATOR_DEFAULT) __YCXX_OMP_NOTHROW;
void* omp_aligned_calloc(__SIZE_TYPE__ alignment, __SIZE_TYPE__ count, __SIZE_TYPE__ size,
                        omp_allocator_handle_t allocator __YCXX_OMP_ALLOCATOR_DEFAULT) __YCXX_OMP_NOTHROW;
void omp_free(void* ptr, omp_allocator_handle_t allocator __YCXX_OMP_ALLOCATOR_DEFAULT) __YCXX_OMP_NOTHROW;

#undef __YCXX_OMP_ALLOCATOR_DEFAULT
#undef __YCXX_OMP_NOTHROW
#ifdef __cplusplus
}
#endif

#endif

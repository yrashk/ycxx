extern "C" int omp_get_thread_num() noexcept;

int main() {
    int result[2]{};
#pragma omp simd order(concurrent)
    for (int i = 0; i < 2; ++i) result[i] = omp_get_thread_num(); //! error
    return result[0] + result[1];
}

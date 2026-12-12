// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 15
// CHECKS: separate-initial-thread-groups

#include <pthread.h>
#include "../coverage-checks.h"

void publish_phase(int& phase, int value) noexcept {
#pragma omp atomic write release
    phase = value;
}

void await_phase(const int& phase, int value) noexcept {
    int observed = 0;
    do {
#pragma omp atomic read acquire
        observed = phase;
    } while (observed != value);
}

extern "C" void* enter_critical_from_pthread(void* argument) noexcept {
    int* shared = static_cast<int*>(argument);
    await_phase(shared[0], 1);
#pragma omp critical(critical_fixture_initial_groups)
    {
        shared[1] = 67;
        publish_phase(shared[0], 2);
    }
    return nullptr;
}

int main() {
    ycxx_test::Checks<1> checks;
    int shared[2] = {};
    pthread_t peer;
    bool completed = false;
    if (pthread_create(&peer, nullptr, enter_critical_from_pthread, shared) == 0) {
        int received = 0;
#pragma omp critical(critical_fixture_initial_groups)
        {
            publish_phase(shared[0], 1);
            await_phase(shared[0], 2);
            received = shared[1];
        }
        completed = pthread_join(peer, nullptr) == 0 && received == 67;
    }
    checks.check("separate-initial-thread-groups", completed);
    checks.report();
    return checks.passed() ? 0 : 1;
}

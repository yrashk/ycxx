#include <random>
#include <vector>
#include <algorithm>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::mt19937 gen(12345);
    std::mt19937 gen2(12345);
    CHECK(gen() == gen2());
    std::uniform_int_distribution<int> dice(1, 6);
    int counts[7] = {};
    for (int i = 0; i < 6000; ++i) {
        int r = dice(gen);
        CHECK(r >= 1 && r <= 6);
        ++counts[r];
    }
    for (int i = 1; i <= 6; ++i) CHECK(counts[i] > 800 && counts[i] < 1200);
    std::uniform_real_distribution<double> u(0.0, 1.0);
    double x = u(gen);
    CHECK(x >= 0.0 && x < 1.0);
    std::normal_distribution<double> n(10.0, 1.0);
    double sum = 0;
    for (int i = 0; i < 1000; ++i) sum += n(gen);
    CHECK(sum / 1000 > 9.8 && sum / 1000 < 10.2);
    std::vector<int> v{1, 2, 3, 4, 5};
    std::shuffle(v.begin(), v.end(), gen);
    std::sort(v.begin(), v.end());
    CHECK(v[4] == 5);
    std::mt19937 d;
    d.discard(9999);
    CHECK(d() == 4123659995u);
    std::bernoulli_distribution coin(0.5);
    (void)coin(gen);
    std::random_device rd;
    (void)rd();
    return 0;
}

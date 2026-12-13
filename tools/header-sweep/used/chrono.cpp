#include <chrono>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
using namespace std::chrono_literals;
int main() {
    auto d = 1h + 30min + 15s;
    CHECK(std::chrono::duration_cast<std::chrono::seconds>(d).count() == 5415);
    std::chrono::milliseconds ms = 2s;
    CHECK(ms.count() == 2000);
    auto t0 = std::chrono::steady_clock::now();
    auto t1 = std::chrono::steady_clock::now();
    CHECK(t1 >= t0);
    auto now = std::chrono::system_clock::now();
    CHECK(now.time_since_epoch().count() > 0);
    std::chrono::year_month_day ymd{std::chrono::year{2024} / 2 / 29};
    CHECK(ymd.ok());
    std::chrono::sys_days sd = ymd;
    std::chrono::year_month_day next{sd + std::chrono::days{1}};
    CHECK(next.month() == std::chrono::March && next.day() == std::chrono::day{1});
    CHECK(std::chrono::weekday{sd} == std::chrono::Thursday);
    auto h = std::chrono::floor<std::chrono::hours>(d);
    CHECK(h.count() == 1);
    return 0;
}

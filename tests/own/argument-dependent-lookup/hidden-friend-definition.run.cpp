// CHECKS: through-adl telemetry-score decode
#include "../coverage-checks.h"
namespace telemetry {
class Packet {
    int reading;

public:
    Packet(int input) : reading(input) {}

    friend int score(const Packet& packet) {
        return packet.reading + adjustment;
    }

private:
    static constexpr int adjustment = 7;
};
}

int through_adl(int input) {
    telemetry::Packet packet(input);
    return score(packet);
}

namespace telemetry {
int score(const Packet& packet);
}

namespace delegated {
class B {
    int reading;

public:
    B(int input) : reading(input) {}

    friend int decode(const B& value);
};

struct A {
    friend int decode(const B& value) {
        return value.reading;
    }
};
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    checks.fail_if("through-adl", (through_adl(23) != 30) ? true : false);

    telemetry::Packet packet(37);
    checks.fail_if("telemetry-score", (telemetry::score(packet) != 44) ? true : false);

    delegated::B value(61);
    const int final_status = decode(value) == 61 ? 0 : 3;
    checks.check("decode", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}

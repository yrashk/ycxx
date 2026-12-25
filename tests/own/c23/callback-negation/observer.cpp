extern "C" {
#define callback_missing cxx_missing
#define callback_grouped cxx_grouped
#define callback_short_circuit cxx_short_circuit
#include "guards.h"
#undef callback_missing
#undef callback_grouped
#undef callback_short_circuit

int callback_missing(Table);
int callback_grouped(ReadTable);
int callback_short_circuit(ReadTable);
}

static int invoked;

extern "C" int observed_callback(int input)
{
    ++invoked;
    return input;
}

int main()
{
    ReviewTable absent{7, nullptr, nullptr, nullptr};
    ReviewTable first_only{9, observed_callback, nullptr, nullptr};
    ReviewTable second_only{11, nullptr, observed_callback, nullptr};
    if (callback_missing(&absent) != 17 || callback_missing(&first_only) != 23 || callback_missing(&second_only) != 17 ||
        cxx_missing(&absent) != 17 || cxx_missing(&first_only) != 23 || cxx_missing(&second_only) != 17)
        return 1;
    if (callback_grouped(&absent) != -31 || callback_grouped(&first_only) != -31 || callback_grouped(&second_only) != 43 ||
        cxx_grouped(&absent) != -31 || cxx_grouped(&first_only) != -31 || cxx_grouped(&second_only) != 43)
        return 2;
    if (callback_short_circuit(nullptr) != 47 || callback_short_circuit(&absent) != 47 ||
        callback_short_circuit(&first_only) != 53 || callback_short_circuit(&second_only) != 47 ||
        cxx_short_circuit(nullptr) != 47 || cxx_short_circuit(&absent) != 47 ||
        cxx_short_circuit(&first_only) != 53 || cxx_short_circuit(&second_only) != 47)
        return 3;
    return invoked != 0;
}

extern "C" {
int call_visible_mode(const unsigned char *, unsigned long);
int call_local_mode(int);
int call_parameter_mode(int, const unsigned char *, unsigned long);

#define call_visible_mode cxx_visible_mode
#define call_local_mode cxx_local_mode
#define call_parameter_mode cxx_parameter_mode
#include "calls.h"
#undef call_visible_mode
#undef call_local_mode
#undef call_parameter_mode
}

static unsigned char first_cookie;
static unsigned char second_cookie;
static int seen_mode;
static unsigned long seen_amount;
static const unsigned char *seen_cookie;
static int seen_next;
static int seen_prior;
static unsigned calls;

extern "C" int observe_mode(int mode, unsigned long amount, const unsigned char *cookie, int next)
{
    seen_mode = mode;
    seen_amount = amount;
    seen_cookie = cookie;
    seen_next = next;
    return 40 + ++calls;
}

extern "C" int observe_plain_mode(int mode, int next, int prior)
{
    seen_mode = mode;
    seen_next = next;
    seen_prior = prior;
    return 40 + ++calls;
}

static bool observed(int mode, unsigned long amount, const unsigned char *cookie)
{
    return seen_mode == mode && seen_amount == amount && seen_cookie == cookie && seen_next == 13;
}

int main()
{
    if (call_visible_mode(&first_cookie, 0x100000006UL) != 41 || !observed(-7, 0x100000008UL, &first_cookie))
        return 1;
    if (call_local_mode(-38) != 42 || seen_mode != 31 || seen_next != 13 || seen_prior != -38)
        return 2;
    if (call_parameter_mode(-23, nullptr, 0UL) != 43 || !observed(-23, 0UL, nullptr))
        return 3;
    if (cxx_visible_mode(&second_cookie, ~0UL) != 44 || !observed(-7, 1UL, &second_cookie))
        return 4;
    if (cxx_local_mode(59) != 45 || seen_mode != 31 || seen_next != 13 || seen_prior != 59)
        return 5;
    if (cxx_parameter_mode(47, nullptr, 2UL) != 46 || !observed(47, 2UL, nullptr))
        return 6;
    return 0;
}

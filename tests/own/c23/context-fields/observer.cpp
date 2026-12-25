extern "C" {
#define invoke_member_arguments cxx_invoke
#define forward_member_arguments cxx_forward
#include "calls.h"
#undef invoke_member_arguments
#undef forward_member_arguments

int invoke_member_arguments(const VisitRecord *, int);
int forward_member_arguments(const VisitRecord *, int);
}

static int first_cookie;
static int second_cookie;
static void *first_seen;
static const void *last_seen;
static int code_seen;
static int calls;

extern "C" int observe_indirect(void *first, int code, const void *last)
{
    first_seen = first;
    last_seen = last;
    code_seen = code;
    ++calls;
    return 100 + code;
}

extern "C" int observe_direct(void *first, int code, const void *last)
{
    first_seen = first;
    last_seen = last;
    code_seen = code;
    ++calls;
    return 200 + code;
}

static bool observed(void *first, int code, const void *last, int count)
{
    return first_seen == first && code_seen == code && last_seen == last && calls == count;
}

static int replace_callback(VisitRecord *table)
{
    table->visit = observe_direct;
    return 67;
}

int main()
{
    const VisitRecord both{71, observe_indirect, &first_cookie, &second_cookie};
    const VisitRecord null_context{73, observe_indirect, nullptr, &first_cookie};
    if (invoke_member_arguments(&both, 17) != 117 || !observed(&first_cookie, 17, &second_cookie, 1))
        return 1;
    if (forward_member_arguments(&both, -13) != 187 || !observed(&second_cookie, -13, &first_cookie, 2))
        return 2;
    if (invoke_member_arguments(&null_context, 0) != 100 || !observed(nullptr, 0, &first_cookie, 3))
        return 3;
    if (forward_member_arguments(&null_context, 37) != 237 || !observed(&first_cookie, 37, nullptr, 4))
        return 4;
    if (cxx_invoke(&both, 41) != 141 || !observed(&first_cookie, 41, &second_cookie, 5))
        return 5;
    if (cxx_forward(&both, -29) != 171 || !observed(&second_cookie, -29, &first_cookie, 6))
        return 6;
    if (cxx_invoke(&null_context, 53) != 153 || !observed(nullptr, 53, &first_cookie, 7))
        return 7;
    if (cxx_forward(&null_context, 59) != 259 || !observed(&first_cookie, 59, nullptr, 8))
        return 8;
    VisitRecord ordered{79, observe_indirect, &first_cookie, &second_cookie};
    if (ordered.visit(ordered.context, replace_callback(&ordered), ordered.alternate) != 167 ||
        !observed(&first_cookie, 67, &second_cookie, 9) || ordered.visit != observe_direct)
        return 9;
    return 0;
}

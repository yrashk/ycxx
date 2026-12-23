extern "C" {
#include "dispatch.h"

int invoke_selected(const DispatchTable *table, int left, int right);
int invoke_alternate(DispatchTable *table, int value);
int invoke_early(const DispatchTable *table, int value);

#define invoke_selected cpp_invoke_selected
#define invoke_alternate cpp_invoke_alternate
#define invoke_early cpp_invoke_early
#include "dispatch.run.c"
#undef invoke_early
#undef invoke_alternate
#undef invoke_selected
}

namespace {
int calls;
int selected;
int first_argument;
int second_argument;
int third_argument;

void remember(int which, int first, int second, int third)
{
    ++calls;
    selected = which;
    first_argument = first;
    second_argument = second;
    third_argument = third;
}

bool observed(int count, int which, int first, int second, int third)
{
    return calls == count && selected == which && first_argument == first &&
           second_argument == second && third_argument == third;
}
}

extern "C" int eval_one(int first, int second, int third)
{
    remember(1, first, second, third);
    return first + 3 * second - third;
}

extern "C" int eval_two(int first, int second, int third)
{
    remember(2, first, second, third);
    return first - 2 * second + third;
}

int main()
{
    DispatchTable first{191, eval_one, eval_two};
    DispatchTable second{193, eval_two, eval_one};
    DispatchTable empty{197, nullptr, eval_two};

    if (invoke_selected(nullptr, 3, 5) != -31 || invoke_selected(&empty, 3, 5) != -31 || calls != 0)
        return 1;
    if (invoke_selected(&first, -9, 17) != 53 || !observed(1, 1, 17, 9, -9))
        return 2;
    if (invoke_alternate(&first, -11) != -22 || !observed(2, 2, -11, 17, 23))
        return 3;
    if (invoke_selected(&second, 5, 13) != 0 || !observed(3, 2, 13, 9, 5))
        return 4;
    if (cpp_invoke_selected(&empty, 3, 5) != -31 || calls != 3)
        return 5;
    if (cpp_invoke_selected(&first, -9, 17) != 53 || !observed(4, 1, 17, 9, -9))
        return 6;
    if (cpp_invoke_alternate(&second, -13) != 15 || !observed(5, 1, -13, 17, 23))
        return 7;
    if (invoke_early(&second, 0) != 7 || calls != 5)
        return 8;
    if (invoke_early(&second, -19) != 37 || !observed(6, 1, -19, 29, 31))
        return 9;
    if (cpp_invoke_early(&first, -19) != -46 || !observed(7, 2, -19, 29, 31))
        return 10;
    return 0;
}

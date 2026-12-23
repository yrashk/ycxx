enum { StreamError = -17, Ready = 6, Next };
#define EARLY_ERROR StreamError

typedef int Result;
extern int enum_body_file_value;

int enum_body_early(int flag)
{
    int checked = flag;
    if (!checked) {
        return EARLY_ERROR;
    }
    return Ready + Next;
}

int enum_body_condition(int flag)
{
    if (flag == Ready)
        return Next;
    return StreamError;
}

int enum_body_shadow(int input)
{
    int Ready = input;
    if (Ready)
        return Ready + Next;
    return StreamError;
}

int enum_body_loop(int input)
{
    int answer = 0;
    while (input > Ready) {
        answer = input;
        input = 0;
    }
    return answer;
}

Result enum_body_file(void)
{
    return enum_body_file_value + Next;
}

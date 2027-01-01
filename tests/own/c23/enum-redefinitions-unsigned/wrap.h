enum Code : unsigned int { Wrapped = 0xffffffffU + 1U, Successor };
int read_code(enum Code value) { return value; }

int main(void)
{
    if (read_code(Wrapped) != 0) return 1;
    return read_code(Successor) != 1;
}

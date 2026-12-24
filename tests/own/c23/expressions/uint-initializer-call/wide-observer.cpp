extern "C" unsigned long wide(void);

int main()
{
    return wide() != 0xfffffffaUL;
}

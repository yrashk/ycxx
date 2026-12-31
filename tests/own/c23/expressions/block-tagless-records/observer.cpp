extern "C" int copy_pair(int);
extern "C" int selected(int);
extern "C" int omitted(int);

int main()
{
    if (copy_pair(17) != 20 || copy_pair(-23) != -20) return 1;
    if (selected(29) != 29 || selected(-31) != -31) return 2;
    return omitted(37) != 37;
}

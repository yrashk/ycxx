extern "C" int initialize(int);
extern "C" int assign(int);

int main()
{
    if (initialize(37) != 55 || initialize(-41) != -23) return 1;
    return assign(43) != 72 || assign(-47) != -18;
}

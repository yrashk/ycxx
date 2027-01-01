struct Row {
    int a;
    alignas(16) int b;
    int c;
};
struct Group {
    int tag;
    alignas(8) int first;
    alignas(8) int second;
};

extern "C" {
extern Row sample;
extern Group group;
int read_row(const Row *);
}

int main()
{
    if (sample.a != 19 || sample.b != 43 || sample.c != 71)
        return 1;
    if (group.tag != 31 || group.first != 59 || group.second != 83)
        return 2;
    if (read_row(&sample) != -28)
        return 3;
    Row local{97, 107, 53};
    return read_row(&local) != 54;
}

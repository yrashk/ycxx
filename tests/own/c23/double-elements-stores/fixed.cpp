struct Row { int tag; double d[3]; };
extern "C" {
extern Row *current;
void store(int);
}

int main()
{
    Row row = {17, {11., 13., 19.}};
    current = &row;
    store(-37);
    if (row.tag != 17 || row.d[1] != -37.) return 1;
    return row.d[0] != 11. || row.d[2] != 19.;
}

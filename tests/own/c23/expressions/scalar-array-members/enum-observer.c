struct Row { int a[3]; };
extern struct Row row;

int main(void)
{
    return row.a[0] != 0 || row.a[1] != 0 || row.a[2] != 2;
}

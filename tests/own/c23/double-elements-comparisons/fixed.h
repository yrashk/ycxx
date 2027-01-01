struct Row { int n; double d[2]; };

int check(struct Row *p)
{
    p->d[0] = 42;
    p->d[1] = 4.2;
    if (p->d[0] == 42 && p->d[1] == 4.2) return p->d[0] == p->d[1];
    return 1;
}

int main(void)
{
    struct Row row = {};
    return check(&row);
}

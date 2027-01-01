struct Row { int n; double d[3]; };

int locate(struct Row *p, int i)
{
    double *first = &p->d[i++];
    if (i != 2) return 1;
    const double *view = &(p->d[i++]);
    if (i != 3) return 2;
    if (first != &p->d[1]) return 3;
    return view != &(p->d[2]);
}

int main(void)
{
    struct Row row = {};
    return locate(&row, 1);
}

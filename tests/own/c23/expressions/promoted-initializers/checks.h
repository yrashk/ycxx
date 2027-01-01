static int points;
static int entries;

int inspect_point(struct Point *p)
{
#ifdef __cplusplus
    int x = p->position.x;
    int y = p->position.y;
#else
    int x = p->x;
    int y = p->y;
#endif
    ++points;
    if (points == 1) return p->head != 0 || x != 59 || y != 13 || p->tail != 17;
    if (points == 2) return p->head != 19 || x != 61 || y != 29 || p->tail != 31;
    return p->head != 0 || x != 0 || y != 67 || p->tail != 0;
}

int inspect_alias(struct Entry *p)
{
    ++entries;
    return p->head != 0 || p->alias != 71 || p->tail != 41;
}

int inspect_value(struct Entry *p)
{
    ++entries;
    return p->head != 43 || p->value != 73 || p->tail != 53;
}

int main(void)
{
    if (onward(59) || points != 1) return 1;
    if (update(61) || points != 2) return 2;
    if (sparse(67) || points != 3) return 3;
    if (select_alias(71) || entries != 1) return 4;
    if (select_value(73) || entries != 2) return 5;
    return 0;
}

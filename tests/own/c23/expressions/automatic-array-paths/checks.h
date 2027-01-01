static int visits;

int inspect(struct Row *p)
{
    ++visits;
    if (visits == 1)
        return p->head != 3 || p->a[0] != 5 || p->a[1] != 47 || p->a[2] != 7 || p->end != 11;
    if (visits == 2)
        return p->head != 0 || p->a[0] != 0 || p->a[1] != 54 || p->a[2] != 13 || p->end != 17;
    if (visits == 3)
        return p->head != 19 || p->a[0] != 59 || p->a[1] != 0 || p->a[2] != 0 || p->end != 23;
    if (visits == 4)
        return p->head != 0 || p->a[0] != 61 || p->a[1] != 0 || p->a[2] != 0 || p->end != 31;
    if (visits == 5)
        return p->head != 0 || p->a[0] != 37 || p->a[1] != 67 || p->a[2] != 43 || p->end != 0;
    return 1;
}

int main(void)
{
    if (flat(47) || visits != 1) return 1;
    if (onward(53) || visits != 2) return 2;
    if (interrupt(59) || visits != 3) return 3;
    if (replace(61) || visits != 4) return 4;
    if (patch(67) || visits != 5) return 5;
    return 0;
}

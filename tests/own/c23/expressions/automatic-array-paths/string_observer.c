struct Text { char a[6]; int end; };
int build_text(int n);

static int visits;

int inspect_text(struct Text *p)
{
    ++visits;
    if (p->a[0] != 'x' || p->a[1] != 'Q' || p->a[2] != 'z') return 1;
    if (p->a[3] || p->a[4] || p->a[5]) return 2;
    return p->end != 47;
}

int main(void)
{
    return build_text('Q') || visits != 1;
}

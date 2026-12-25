typedef char GlyphUnit;

void view_mutable(GlyphUnit *);
int count_empty(const GlyphUnit *);

int call_with_literals(void)
{
    view_mutable("Pine7");
    return count_empty("");
}

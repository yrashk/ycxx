// N3096 6.7.10. Replacing a string clears its tail. A later element update retains the other bytes.
// PEER: string_observer.c
// EXIT: 0
struct Text { char a[6]; int end; };
int inspect_text(struct Text *p);

int build_text(int n)
{
    struct Text text = {.a = "abcde", .a = "xyz", 47, .a[1] = n};
    return inspect_text(&text);
}

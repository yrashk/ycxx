// N3096 6.3.2.1, 6.5.2.2, 6.5.16.1, 6.7.10 and 6.8.6.4.
struct Pair { int left; int right; };
static const struct Pair root = { -31, 73 };
struct Pair snapshot(void) { return root; }
int inspect(struct Pair p) { return p.right; }
int main(void)
{
    struct Pair local = root;
    if (local.left != -31) return 1;
    local.right = 17;
    if (inspect(root) != 73) return 2;
    local = root;
    if (local.right != 73) return 3;
    struct Pair saved = snapshot();
    return saved.left != -31;
}

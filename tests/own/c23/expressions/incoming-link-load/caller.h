struct Opaque { int payload; };

int main(void)
{
    struct Node a = {17};
    struct Node b = {29};
    struct Opaque token = {42};
    Entry *link = &a;
    const Entry *view = &b;
    Opaque *slot = &token;
    if (!matches(&link, &a) || matches(&link, &b)) return 1;
    if (!views(&view, &b) || views(&view, &a)) return 2;
    if (!pending(&slot, &token) || pending(&slot, nullptr)) return 3;
    if (link != &a || view != &b || slot != &token) return 4;
    link = &b;
    if (!matches(&link, &b) || matches(&link, &a)) return 5;
    link = nullptr;
    view = nullptr;
    slot = nullptr;
    if (!matches(&link, nullptr) || !views(&view, nullptr) || !pending(&slot, nullptr)) return 6;
    if (matches(&link, &a) || views(&view, &b) || pending(&slot, &token)) return 7;
    if (link || view || slot) return 8;
    return a.value != 17 || b.value != 29 || token.payload != 42;
}

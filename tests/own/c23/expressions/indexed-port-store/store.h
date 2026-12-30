struct Outlet {
    int *destination;
};

struct Panel {
    struct Outlet outlets[2];
};

static int first = 7;
static int second = 13;
static struct Panel panel = { { { &first }, { &second } } };

int main(void) {
    *panel.outlets[1].destination = 41;
    if (second != 41 || first != 7)
        return 1;
    *panel.outlets[0].destination = 23;
    return first != 23 || second != 41;
}

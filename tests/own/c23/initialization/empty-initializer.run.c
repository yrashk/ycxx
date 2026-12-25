struct node {
    struct node *next;
    unsigned int mark;
};

struct chain {
    struct node entries[2];
    unsigned int count;
};

static struct chain published = {};

int main(void) {
    int status = {};
    struct node *head = {};
    unsigned int slots[3] = {};
    struct chain working = {};

    if (status != 0 || head != 0)
        return 1;
    if (slots[0] != 0U || slots[1] != 0U || slots[2] != 0U)
        return 2;
    if (working.count != 0U || working.entries[0].mark != 0U || working.entries[1].mark != 0U)
        return 3;
    if (working.entries[0].next != 0 || working.entries[1].next != 0)
        return 4;
    if (published.count != 0U || published.entries[0].mark != 0U || published.entries[1].mark != 0U)
        return 5;
    return published.entries[0].next != 0 || published.entries[1].next != 0;
}

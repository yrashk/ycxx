#ifndef TEST_C23_MAILBOX_H
#define TEST_C23_MAILBOX_H

typedef struct Mailbox {
    int sequence;
    char *label;
    const char *description;
    const int seal;
} Mailbox;
typedef Mailbox *MailboxRef;

int erase_label(struct Mailbox *box, int keep);
int erase_description(struct Mailbox *box);
int erase_label_again(struct Mailbox *box);

#endif

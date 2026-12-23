#include "mailbox.h"

int main(void)
{
    char label[] = "prefix";
    const char description[] = "suffix";
    Mailbox mail = {113, label, description, 127};

    if (erase_label(nullptr, 0) != 13 || erase_description(nullptr) != 19)
        return 1;
    if (erase_label(&mail, 1) != 17 || mail.label != label || mail.description != description)
        return 2;
    if (erase_label(&mail, 0) != 31 || mail.label != nullptr || mail.description != description)
        return 3;
    mail.label = label;
    if (erase_description(&mail) != 37 || mail.label != label || mail.description != nullptr)
        return 4;
    mail.description = description;
    if (erase_label_again(&mail) != 41 || mail.label != nullptr || mail.description != description)
        return 5;
    if (mail.sequence != 113 || mail.seal != 127 || label[0] != 'p' || description[0] != 's')
        return 6;
    return 0;
}

#include "message.h"

extern "C" {
int clear_message(Message *, int);
int missing_text(const char *);
int present_text(const char *);
}

int main()
{
    char text[] = "record";
    char scratch[] = "scratch";
    char label[] = "label";
    const char description[] = "description";
    Message message = {23, text, scratch, label, description, 29};
    if (clear_message(nullptr, 0) != 11)
        return 1;
    if (clear_message(&message, 1) != 13 || message.text != text || message.workspace != scratch ||
        message.label != label || message.description != description)
        return 2;
    if (missing_text(text) != 0 || present_text(text) != 1 ||
        missing_text(nullptr) != 1 || present_text(nullptr) != 0)
        return 3;
    if (clear_message(&message, 0) != 17 || message.text != nullptr || message.workspace != nullptr ||
        message.label != nullptr || message.description != nullptr)
        return 4;
    if (message.code != 23 || message.marker != 29 || text[0] != 'r' || scratch[0] != 's' ||
        label[0] != 'l' || description[0] != 'd')
        return 5;
    return 0;
}

// [conv.ptr] and [expr.assign]. Grouping preserves the null pointer constants.
#include "message.h"

void clear_workspace(MessageRef const message) {
    message->workspace = (0x0UL);
    message->description = (nullptr);
}

int main() {
    char data[] = "text";
    Message message{3, data, data, data, data, 7};
    clear_workspace(&message);
    if (message.workspace != nullptr || message.description != nullptr) return 1;
    return message.text != data || message.label != data || message.marker != 7;
}

#define MESSAGE_NULL ((void *)0)

typedef struct Message {
    int code;
    const char *text;
    char *workspace;
    char *label;
    const char *description;
    const int marker;
} Message;

typedef Message *MessageRef;

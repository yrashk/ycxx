struct Ticket {
    int serial;
};

void *find_ticket(int);
void note_void(int *, int);
int note_int(int *, int);

int return_after_void(int take, int initial, int code)
{
    int value = initial;
    if (take != 0) {
        note_void(&value, code);
        return value;
    }
    return 71;
}

int return_after_int(int take, int initial, int code)
{
    int value = initial;
    if (take == 0) {
        note_int(&value, code);
        return value;
    }
    return -73;
}

int return_after_lookup(int initial, int code)
{
    int value = initial;
    struct Ticket *ticket;
    ticket = (struct Ticket *)find_ticket(code);
    if (!ticket) {
        note_void(&value, code);
        return value;
    }
    return 79;
}

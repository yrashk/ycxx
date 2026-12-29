static int relay(Entry value) {
    int status = receive(&value, value);
    if (status) return 1;
    return value.time != 99 || value.delta != -5;
}

int main(void) {
    struct Event event = {17, -5};
    if (relay(event)) return 1;
    if (event.time != 17 || event.delta != -5) return 2;
    if (receive(&event, event)) return 3;
    if (event.time != 99 || event.delta != -5) return 4;

    struct Packet packet = {7, -11, 13, -17};
    return combine(1, 2, 3, 4, 5, 6, 7, packet, 8);
}

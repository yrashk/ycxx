// EXIT: 29
typedef struct Channel *ChannelPtr;

int receive(ChannelPtr channel, int result) { return result; }
int relay(ChannelPtr const channel, int result) { return receive(channel, result); }
int main(void) { return relay(nullptr, 29); }

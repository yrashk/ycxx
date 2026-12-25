typedef struct Sender *SenderPtr;
typedef struct Receiver *ReceiverPtr;

int receive(ReceiverPtr channel);
int relay(SenderPtr channel) { return receive(channel); } //! error@+0:47

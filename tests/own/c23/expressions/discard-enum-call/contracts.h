#ifndef C23_DISCARD_ENUM_CALL_CONTRACTS_H
#define C23_DISCARD_ENUM_CALL_CONTRACTS_H

typedef enum { ReplyLow = -31, ReplyHigh = 29 } Reply;
typedef Reply ReplyAlias;
typedef int Code;
enum { DispatchStamp = 17 };

ReplyAlias publish_reply(int *, Code, int);
Reply publish_reply(int *, int, int);

#endif

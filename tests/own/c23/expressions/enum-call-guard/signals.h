#ifndef C23_ENUM_CALL_GUARD_SIGNALS_H
#define C23_ENUM_CALL_GUARD_SIGNALS_H

typedef enum { ResponseLow = -31, ResponseMatch = -13, ResponseHigh = 29 } Response;
typedef Response Reply;
typedef int Payload;

Reply fetch_response(Payload);
Response fetch_response(int);

enum { ExpectedResponse = -13 };

#endif

#pragma once

namespace records {
typedef struct {
  enum Code { ready = 40 };
  struct Payload {
    int value;
  };
  Payload payload;
  Code code;
} *RecordPointer, Record, AnotherName;

int read(RecordPointer record);
int read_value(const AnotherName::Payload& payload);
}

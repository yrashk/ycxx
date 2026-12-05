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

namespace linkage_lookup {
constexpr int Bound = 3;
constexpr int OtherBound = 4;

namespace member_lookup {
typedef struct {
  struct Alias;
  struct Alias { int value; } inner;
} Alias;

typedef struct {
  struct Nested { int values[Bound + OtherBound]; } nested;
} Bound, OtherBound;

static_assert(sizeof(Bound::Nested) == 7 * sizeof(int));
static_assert(sizeof(OtherBound::Nested) == sizeof(Bound::Nested));
}
}

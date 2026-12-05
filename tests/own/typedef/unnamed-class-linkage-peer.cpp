#include "unnamed-class-linkage.h"

int records::read(RecordPointer record) {
  return record->payload.value + record->code;
}

int records::read_value(const AnotherName::Payload& payload) {
  return payload.value;
}

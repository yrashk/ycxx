#include "records.h"

int callback_missing(Table table)
{
    if (!table->first)
        return 17;
    return 23;
}

int callback_grouped(ReadTable table)
{
    if (((!((table->second)))))
        return -31;
    return 43;
}

// N3096 6.7.8p3 and 6.7.6.3p14. The definition spells out the pointer through the record typedef.
int callback_short_circuit(ReadTable);
int callback_short_circuit(const ReviewTable *table)
{
    if (table == 0 || !table->first)
        return 47;
    return 53;
}

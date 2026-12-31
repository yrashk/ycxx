#include "layout.h"
extern "C" {
#include "api.h"
}

int main() {
    if (grid_count() != __builtin_offsetof(Header, site.grid.count))
        return 1;
    if (site_count() != __builtin_offsetof(Header, site.reading.count))
        return 2;
    if (detail_count() != __builtin_offsetof(Header, details.count))
        return 3;
    if (payload_code() != __builtin_offsetof(Header, payload))
        return 4;
    return payload_raw() != payload_code();
}

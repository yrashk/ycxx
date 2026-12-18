unsigned long scalar_comma_for(unsigned long trips, unsigned long seed, unsigned long total,
                               unsigned long step)
{
    unsigned int state = 0U;
    for (state = seed, step = state + 1UL, total += step; trips;
         trips = trips - 1UL, step = state + step + 1UL, total += step) {
        total = total * 10UL + state, state += step, total += state;
    }
    return total;
}

unsigned long scalar_comma_while(unsigned long trips, unsigned long seed, unsigned long total,
                                 unsigned long item)
{
    while (trips)
        item = seed, total += item, trips = trips - 1UL;
    return total;
}

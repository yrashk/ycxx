void add_from_peer(int& value) noexcept {
#pragma omp critical(critical_fixture_split_counter)
    {
        value += 3;
    }
}

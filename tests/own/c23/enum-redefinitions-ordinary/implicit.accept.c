// N3096 6.7.2.2 and 6.7.2.3. The implicit successor restarts from the preceding explicit value.
enum Phase { Start = 3, Pause, Stop };
enum Phase { Stop = 5, Start = 3, Pause };
enum Phase { Start = 3, Pause, Stop };

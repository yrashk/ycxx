// N3096 6.2.1, 6.2.4 and 6.7.10. The inner declaration hides the initialized short object.
// EXIT: 0
enum Span : short { Floor = -32768, Upper = 29 };
typedef enum Span Distance;
enum Sign : int { Down = -503 };
Distance origin = Floor;
int main(void)
{
    const Distance point = origin;
    if (sizeof(point) != sizeof(short)) return 1;
    {
        enum Sign point = Down;
        if (sizeof(point) != sizeof(int)) return 2;
        if (point != -503) return 3;
    }
    return point != -32768;
}

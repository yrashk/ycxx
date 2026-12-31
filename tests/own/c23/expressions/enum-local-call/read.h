#include "api.h"

int ordinary(int input) {
    Reply response = fetch(input);
    return response;
}

int constant(int input) {
    const Reply response = fetch(input);
    return response;
}

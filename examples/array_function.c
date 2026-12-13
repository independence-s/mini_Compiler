int fib(int n);

int sum(const int values[], int count) {
    int i = 0, total = 0;
    while (i < count) {
        total = total + values[i];
        i = i + 1;
    }
    return total;
}

int *third(int *first) {
    return 2 + first;
}

int main(void) {
    int values[3];
    int *first = values, *last = third(first);
    const int *empty = 0;
    values[0] = 10;
    *(last - 1) = 4;
    *last = fib(6);
    if (empty == 0 && last != 0)
        return sum(values, 3);
    return 99;
}

int fib(int n) {
    if (n < 2)
        return n;
    return fib(n - 1) + fib(n - 2);
}

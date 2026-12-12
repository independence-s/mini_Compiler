int main() {
    int n, total, zero;
    char byte;
    float scaled;

    n = 0;
    total = 0;
    zero = 0;
    byte = '\xFF';
    while (n < 3 && n != 7) {
        if (n % 2 == 0) {
            int n;
            n = 4;
            total = total + n;
        } else {
            total = total - 1;
        }
        n = n + 1;
    }
    {
        int total;
        total = 123;
    }
    write(total);
    write(-total / 2);
    write(-total % 2);
    write(byte);
    write(byte + 1);

    scaled = byte;
    scaled = (scaled - 250.0) / 2.0;
    write(scaled);
    write(scaled + total);
    write(!(0 && 4 / zero) && (1 || 7 / zero) && (2 && !zero));
    write((scaled >= 2.5) == (n > 1));
    if (scaled < 3) {
        write(-2147483648);
    }
}

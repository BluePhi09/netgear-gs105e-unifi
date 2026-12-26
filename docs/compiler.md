# The compiler's bug

SDCC 4.6.0 for the 8051 miscompiles this with its default options:

```c
void f(uint16_t len) {
    if (len < 60) while (len < 60) b[len++] = 0;
    use(len);           // gets the value len had before the loop
}
```

It showed as short packets that were padded but sent with their old length. `--nogcse` avoids it, and the Makefile sets
it for every file. Other options were not searched for the same fault; when something behaves impossibly, read the
`.asm` file next to the object in `firmware/build`.

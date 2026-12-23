#include "keyboard.h"
#include "io.h"
#include "task.h"

#define KB_DATA_PORT 0x60
#define KB_BUF_SIZE  64

static volatile char kb_buf[KB_BUF_SIZE];
static volatile int head = 0;
static volatile int tail = 0;

static int shift_pressed = 0;
static int caps_lock = 0;
static int extended_sc = 0;
static int ctrl_pressed = 0;

static const char scancode_map[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0,
    '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0, '*', 0, ' '
};

static const char scancode_shift_map[128] = {
    0,  27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0, 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0,
    '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0, '*', 0, ' '
};

/* Scancode make extended (0xE0 xx) → kode tombol internal */
static const unsigned char ext_map[128] = {
    [0x48] = KEY_UP,   [0x50] = KEY_DOWN,  [0x4B] = KEY_LEFT,  [0x4D] = KEY_RIGHT,
    [0x47] = KEY_HOME, [0x4F] = KEY_END,   [0x53] = KEY_DELETE,
};

static void push_char(char ch) {
    int next = (head + 1) % KB_BUF_SIZE;
    if (next != tail) {
        kb_buf[head] = ch;
        head = next;
        task_wake_input(); /* di dalam push_char: semua jalur (huruf & panah) membangunkan penunggu SYS_GETCHAR */
    }
}

void keyboard_handler(void) {
    unsigned char sc = inb(KB_DATA_PORT);

    if (sc == 0xE0) {
        extended_sc = 1;
        outb(0x20, 0x20);
        return;
    }

    if (extended_sc) {
        extended_sc = 0;
        if (sc == 0x1D) {
            ctrl_pressed = 1; /* Right Ctrl (E0 1D) */
        } else if (sc == 0x9D) {
            ctrl_pressed = 0; /* Right Ctrl release (E0 9D) */
        } else if (!(sc & 0x80)) { /* hanya scancode make, bukan release (E0 xx|0x80) */
            unsigned char key = ext_map[sc & 0x7F];
            if (key) push_char((char)key);
        }
        outb(0x20, 0x20);
        return;
    }

    /* Track Left/Right Ctrl press & release */
    if (sc == 0x1D) {
        ctrl_pressed = 1;
        outb(0x20, 0x20); /* EOI: return tanpa EOI membuat PIC in-service bit nyangkut dan Ctrl berikutnya mati */
        return;
    }
    if (sc == 0x9D) {
        ctrl_pressed = 0;
        outb(0x20, 0x20);
        return;
    }

    /* Key release */
    if (sc & 0x80) {
        unsigned char released = sc & 0x7F;
        if (released == 0x2A || released == 0x36) {
            shift_pressed = 0;
        }
        outb(0x20, 0x20);
        return;
    }

    /* Modifier press */
    if (sc == 0x2A || sc == 0x36) {
        shift_pressed = 1;
        outb(0x20, 0x20);
        return;
    }
    if (sc == 0x3A) {
        caps_lock = !caps_lock;
        outb(0x20, 0x20);
        return;
    }

    if (sc < 128) {
        char base = scancode_map[sc];
        if (base != 0) {
            char ch = shift_pressed ? scancode_shift_map[sc] : base;
            if (base >= 'a' && base <= 'z') {
                int upper = shift_pressed ^ caps_lock;
                ch = upper ? (char)(base - 'a' + 'A') : base;
            }

            if (ctrl_pressed) {
                if (ch == 'c' || ch == 'C') {
                    ch = 0x03; /* Ctrl+C (ETX) */
                } else if (ch == 'l' || ch == 'L') {
                    ch = 0x0C; /* Ctrl+L (FF) */
                } else if (ch == 'd' || ch == 'D') {
                    ch = 0x04; /* Ctrl+D (EOF) */
                } else {
                    outb(0x20, 0x20); /* EOI sebelum return (spesifikasi lupa EOI) */
                    return; /* Abaikan kombinasi Ctrl lain agar tidak masuk buffer sebagai huruf biasa */
                }
            }
            push_char(ch);
        }
    }

    outb(0x20, 0x20);
}

int keyboard_getchar(void) {
    while (head == tail) {
        __asm__ volatile ("hlt");
    }
    unsigned char ch = (unsigned char)kb_buf[tail];
    tail = (tail + 1) % KB_BUF_SIZE;
    return (int)ch;
}

int keyboard_try_getchar(void) {
    if (head == tail) return -1;
    unsigned char c = (unsigned char)kb_buf[tail];
    tail = (tail + 1) % KB_BUF_SIZE;
    return (int)c;
}

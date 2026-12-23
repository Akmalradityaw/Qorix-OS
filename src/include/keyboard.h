#ifndef KEYBOARD_H
#define KEYBOARD_H

/* Kode tombol internal (bukan ASCII) untuk tombol skala extended 0xE0 */
#define KEY_UP      0x80
#define KEY_DOWN    0x81
#define KEY_LEFT    0x82
#define KEY_RIGHT   0x83
#define KEY_HOME    0x84
#define KEY_END     0x85
#define KEY_DELETE  0x86

void keyboard_handler(void);
int keyboard_getchar(void); /* return int: KEY_* > 127 tidak muat di char signed */
int keyboard_try_getchar(void);

#endif

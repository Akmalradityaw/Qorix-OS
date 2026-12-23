ASM     = nasm
CC      = gcc
LD      = ld
CFLAGS  = -m32 -ffreestanding -fno-builtin -fno-stack-protector -nostdlib -Isrc/include -Wall -Wextra

OBJS    = build/boot.o build/tables_asm.o build/user_prog.o build/vga.o build/keyboard.o build/serial.o build/ata.o build/tables.o build/memory.o build/paging.o build/fs.o build/task.o build/syscall.o build/kernel.o

all: iso

build:
	mkdir -p build

build/boot.o: src/boot/boot.asm | build
	$(ASM) -f elf32 $< -o $@

build/tables_asm.o: src/boot/tables.asm | build
	$(ASM) -f elf32 $< -o $@

build/hello.bin: src/user/hello.asm | build
	$(ASM) -f bin $< -o $@

build/app.bin: src/user/app.asm | build
	$(ASM) -f bin $< -o $@

build/note.bin: src/user/note.asm | build
	$(ASM) -f bin $< -o $@

build/fault.bin: src/user/fault.asm | build
	$(ASM) -f bin $< -o $@

build/calc.bin: src/user/calc.asm | build
	$(ASM) -f bin $< -o $@

build/user_prog.o: src/boot/user_prog.asm build/hello.bin build/app.bin build/note.bin build/fault.bin build/calc.bin | build
	$(ASM) -f elf32 $< -o $@

build/vga.o: src/drivers/vga.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build/keyboard.o: src/drivers/keyboard.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build/serial.o: src/drivers/serial.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build/ata.o: src/drivers/ata.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build/tables.o: src/kernel/tables.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build/kernel.o: src/kernel/kernel.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build/memory.o: src/kernel/memory.c | build
	$(CC) $(CFLAGS) -c $< -o $@

kernel.bin: $(OBJS) linker.ld
	$(LD) -m elf_i386 -T linker.ld -o $@ $(OBJS)

build/fs.o: src/kernel/fs.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build/paging.o: src/kernel/paging.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build/switch.o: src/boot/switch.asm | build
	$(ASM) -f elf32 $< -o $@

build/task.o: src/kernel/task.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build/syscall.o: src/kernel/syscall.c | build
	$(CC) $(CFLAGS) -c $< -o $@

disk.img:
	dd if=/dev/zero of=disk.img bs=512 count=2048

iso: kernel.bin
	cp kernel.bin iso/boot/kernel.bin
	grub-mkrescue -o qorix.iso iso

run: iso disk.img
	qemu-system-i386 -cdrom qorix.iso -drive file=disk.img,format=raw,bus=0,unit=0 -m 64M -serial stdio

clean:
	rm -rf build kernel.bin qorix.iso iso/boot/kernel.bin

bits 32
section .rodata

global hello_bin_start
global hello_bin_end
global app_bin_start
global app_bin_end
global note_bin_start
global note_bin_end
global fault_bin_start
global fault_bin_end
global calc_bin_start
global calc_bin_end

hello_bin_start:
    incbin "build/hello.bin"
hello_bin_end:

app_bin_start:
    incbin "build/app.bin"
app_bin_end:

note_bin_start:
    incbin "build/note.bin"
note_bin_end:

fault_bin_start:
    incbin "build/fault.bin"
fault_bin_end:

calc_bin_start:
    incbin "build/calc.bin"
calc_bin_end:

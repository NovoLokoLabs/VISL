/* what the phone needs: FruitBasket's host as a program of its own, the screen of an app, letters for icons */
.section .rodata
.balign 16
.globl phone_elf, phone_elf_end, phone_scr, phone_scr_end, phone_plain, phone_plain_end, phone_abc
phone_elf: .incbin "build/visl-phone.elf"
phone_elf_end:
phone_scr: .incbin "build/phone/rbf/screen.rbf"
phone_scr_end:
phone_plain: .incbin "build/phone/plain/rbf/screen.rbf"
phone_plain_end:
phone_abc: .incbin "build/phone/abc.bin"

/* one-shot: the script thread itself calls one system function with six arguments at the start of the script interpreter.
   Lives in free padding for a moment, then the padding is put back to zero. The payload fills in the numbers and the last jump.
   STATE: +0 a place for the function's own answer, +8 order (1 go, 3 taken, 2 done), +16 return value */
.intel_syntax noprefix
 push rax; push rcx; push rdx
 movabs rdx, 0x1122334455667700
 mov eax,1; mov ecx,3; lock cmpxchg [rdx+8],ecx
 jne 1f
 push rsi; push rdi; push r8; push r9; push r10; push r11; push rbx; push rbp
 mov rbp,rsp; and rsp,-32
 mov rbx,rdx
 movabs rdi, 0x1122334455667701
 movabs rsi, 0x1122334455667702
 movabs rdx, 0x1122334455667703
 movabs rcx, 0x1122334455667704
 movabs r8,  0x1122334455667705
 movabs r9,  0x1122334455667706
 movabs rax, 0x1122334455667707
 call rax
 mov [rbx+16],rax; mov dword ptr [rbx+8],2
 mov rsp,rbp; pop rbp; pop rbx; pop r11; pop r10; pop r9; pop r8; pop rdi; pop rsi
1: pop rdx; pop rcx; pop rax
 push rbp; mov rbp,rsp; push r15
 .byte 0xe9; .long 0

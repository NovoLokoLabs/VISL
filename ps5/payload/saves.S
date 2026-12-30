/* story saves of the game: which one is written or read right now. Four calls of the game's save jobs go through here; the game's own function runs first and its
   answer goes on unchanged. For a save of the story ("SARC....") name, a mark of its head, 170h bytes (it holds the time of saving; the game turns what is behind it around in place) and written/read go into a ring
   in VISL's own memory, which visl_save.luau reads. Nothing of the save is changed. Lives in the padding behind the game's code, which the game itself cannot read:
   every number is filled in by the payload (saves.hpp). Runs on the game's file threads, right at a call: only the registers a call may change are used. */
.intel_syntax noprefix
base: .ascii "VISLSAV1"
 .long 0,0,0,0                        /* what the four calls had */
 .long w1-base,w2-base,r1-base,r2-base
 .balign 16
/* the file is written: fd, data, size -> bytes written */
w1: push rbx; push r12; push r13
 mov rbx,rsi; mov r13,rdx
 movabs rax,0x1122334455667701
 call rax
 mov r12,rax; test rax,rax; jle 1f
 cmp r13d,0x200; jb 1f
 movabs rdi,0x1122334455667705
 mov esi,1; call note
1: mov rax,r12; pop r13; pop r12; pop rbx; ret
 .balign 16
/* the autosave goes into the system's save memory: data, size, .. -> yes / no in al */
w2: push rbx; push r12; push r13
 mov rbx,rdi; mov r13,rsi
 movabs rax,0x1122334455667702
 call rax
 mov r12,rax; test al,al; jz 1f
 cmp r13d,0x200; jb 1f
 movabs rdi,0x1122334455667705
 mov esi,1; call note
1: mov rax,r12; pop r13; pop r12; pop rbx; ret
 .balign 16
/* a file is read: folder, name, where to, size -> bytes read */
r1: push rbx; push r12; push r13
 mov rbx,rdx; mov r13,rsi
 movabs rax,0x1122334455667703
 call rax
 mov r12,rax; cmp eax,0x200; jl 1f
 mov rdi,r13
 mov esi,2; call note
1: mov rax,r12; pop r13; pop r12; pop rbx; ret
 .balign 16
/* the autosave was read from the system's save memory, its head is looked at: head, data -> yes / no in al */
r2: push rbx; push r12; push r13
 mov rbx,rsi
 movabs rax,0x1122334455667704
 call rax
 mov r12,rax; test al,al; jz 1f
 movabs rax,0x1122334455667706
 mov rdi,[rax]
 mov esi,2; call note
1: mov rax,r12; pop r13; pop r12; pop rbx; ret
/* rdi = name, esi = 1 written / 2 read, rbx = the bytes */
note: test rdi,rdi; jz 9f
 mov rax,[rdi]; cmp eax,0x43524153; jne 9f
 movabs rcx,0xcbf29ce484222325; movabs r8,0x100000001b3; xor edx,edx
1: xor rcx,[rbx+rdx*8]; imul rcx,r8; mov r9,rcx; shr r9,32; xor rcx,r9; inc edx; cmp edx,46; jb 1b
 movabs r10,0x1122334455667700
 mov edx,1; lock xadd [r10],edx
 lea r11d,[rdx+1]; and edx,15; shl edx,5; lea r10,[r10+rdx+16]
 mov dword ptr [r10+20],0; mov [r10],rax; mov [r10+8],rcx; mov [r10+16],esi; mov [r10+20],r11d   /* the number last: only then it counts */
9: ret

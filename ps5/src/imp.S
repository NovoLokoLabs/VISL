/* generated from VM_IMPORTS in shared.h: jump through S.imp[i] */
.intel_syntax noprefix
.text
.globl sin
.type sin,@function
sin: jmp qword ptr [rip + vm_imp + 0]
.globl cos
.type cos,@function
cos: jmp qword ptr [rip + vm_imp + 8]
.globl tan
.type tan,@function
tan: jmp qword ptr [rip + vm_imp + 16]
.globl asin
.type asin,@function
asin: jmp qword ptr [rip + vm_imp + 24]
.globl acos
.type acos,@function
acos: jmp qword ptr [rip + vm_imp + 32]
.globl atan
.type atan,@function
atan: jmp qword ptr [rip + vm_imp + 40]
.globl atan2
.type atan2,@function
atan2: jmp qword ptr [rip + vm_imp + 48]
.globl sinh
.type sinh,@function
sinh: jmp qword ptr [rip + vm_imp + 56]
.globl cosh
.type cosh,@function
cosh: jmp qword ptr [rip + vm_imp + 64]
.globl tanh
.type tanh,@function
tanh: jmp qword ptr [rip + vm_imp + 72]
.globl exp
.type exp,@function
exp: jmp qword ptr [rip + vm_imp + 80]
.globl log
.type log,@function
log: jmp qword ptr [rip + vm_imp + 88]
.globl log2
.type log2,@function
log2: jmp qword ptr [rip + vm_imp + 96]
.globl log10
.type log10,@function
log10: jmp qword ptr [rip + vm_imp + 104]
.globl pow
.type pow,@function
pow: jmp qword ptr [rip + vm_imp + 112]
.globl fmod
.type fmod,@function
fmod: jmp qword ptr [rip + vm_imp + 120]
.globl modf
.type modf,@function
modf: jmp qword ptr [rip + vm_imp + 128]
.globl frexp
.type frexp,@function
frexp: jmp qword ptr [rip + vm_imp + 136]
.globl ldexp
.type ldexp,@function
ldexp: jmp qword ptr [rip + vm_imp + 144]
.globl strtod
.type strtod,@function
strtod: jmp qword ptr [rip + vm_imp + 152]
.globl strtoul
.type strtoul,@function
strtoul: jmp qword ptr [rip + vm_imp + 160]
.globl strtoull
.type strtoull,@function
strtoull: jmp qword ptr [rip + vm_imp + 168]
.globl snprintf
.type snprintf,@function
snprintf: jmp qword ptr [rip + vm_imp + 176]
.globl vsnprintf
.type vsnprintf,@function
vsnprintf: jmp qword ptr [rip + vm_imp + 184]
.globl strftime
.type strftime,@function
strftime: jmp qword ptr [rip + vm_imp + 192]
.globl gmtime_r
.type gmtime_r,@function
gmtime_r: jmp qword ptr [rip + vm_imp + 200]
.globl localtime_r
.type localtime_r,@function
localtime_r: jmp qword ptr [rip + vm_imp + 208]
.globl time
.type time,@function
time: jmp qword ptr [rip + vm_imp + 216]
.globl clock
.type clock,@function
clock: jmp qword ptr [rip + vm_imp + 224]
.globl difftime
.type difftime,@function
difftime: jmp qword ptr [rip + vm_imp + 232]
.globl clock_gettime
.type clock_gettime,@function
clock_gettime: jmp qword ptr [rip + vm_imp + 240]
.globl scePadReadState
.type scePadReadState,@function
scePadReadState: jmp qword ptr [rip + vm_imp + 248]
.globl sceKernelQueryMemoryProtection
.type sceKernelQueryMemoryProtection,@function
sceKernelQueryMemoryProtection: jmp qword ptr [rip + vm_imp + 256]
.globl sceAudioOutInit
.type sceAudioOutInit,@function
sceAudioOutInit: jmp qword ptr [rip + vm_imp + 264]
.globl sceAudioOutOpen
.type sceAudioOutOpen,@function
sceAudioOutOpen: jmp qword ptr [rip + vm_imp + 272]
.globl sceAudioOutOutput
.type sceAudioOutOutput,@function
sceAudioOutOutput: jmp qword ptr [rip + vm_imp + 280]
.globl sceAudioOutClose
.type sceAudioOutClose,@function
sceAudioOutClose: jmp qword ptr [rip + vm_imp + 288]
.globl scePthreadCreate
.type scePthreadCreate,@function
scePthreadCreate: jmp qword ptr [rip + vm_imp + 296]
.globl scePthreadDetach
.type scePthreadDetach,@function
scePthreadDetach: jmp qword ptr [rip + vm_imp + 304]
.globl scePthreadSetprio
.type scePthreadSetprio,@function
scePthreadSetprio: jmp qword ptr [rip + vm_imp + 312]

/* setjmp / longjmp: rbx rbp r12-r15 rsp rip, mxcsr, x87 control word */
.globl setjmp
setjmp: mov [rdi],rbx; mov [rdi+8],rbp; mov [rdi+16],r12; mov [rdi+24],r13; mov [rdi+32],r14; mov [rdi+40],r15
 lea rdx,[rsp+8]; mov [rdi+48],rdx; mov rdx,[rsp]; mov [rdi+56],rdx; stmxcsr [rdi+64]; fnstcw [rdi+68]; xor eax,eax; ret
.globl longjmp
longjmp: mov eax,esi; test eax,eax; jnz 1f; inc eax
1: ldmxcsr [rdi+64]; fldcw [rdi+68]; mov rbx,[rdi]; mov rbp,[rdi+8]; mov r12,[rdi+16]; mov r13,[rdi+24]; mov r14,[rdi+32]; mov r15,[rdi+40]
 mov rsp,[rdi+48]; jmp qword ptr [rdi+56]
/* hook at the start of the script interpreter (RVA 0xF8ECA0): 55 48 89 e5 41 57 are replaced by jmp vm_entry; nop */
.section .text.entry,"ax"
.globl vm_entry
vm_entry:
 push rbp; mov rbp,rsp; push rax; push rcx; push rdx; push rsi; push rdi; push r8; push r9; push r10; push r11; pushfq; cld
 sub rsp,0x220; and rsp,-32
 vmovups [rsp],ymm0; vmovups [rsp+0x20],ymm1; vmovups [rsp+0x40],ymm2; vmovups [rsp+0x60],ymm3; vmovups [rsp+0x80],ymm4; vmovups [rsp+0xa0],ymm5; vmovups [rsp+0xc0],ymm6; vmovups [rsp+0xe0],ymm7
 stmxcsr [rsp+0x200]
 xor esi,esi
 vzeroupper
 call vm_tick
 ldmxcsr [rsp+0x200]
 vmovups ymm0,[rsp]; vmovups ymm1,[rsp+0x20]; vmovups ymm2,[rsp+0x40]; vmovups ymm3,[rsp+0x60]; vmovups ymm4,[rsp+0x80]; vmovups ymm5,[rsp+0xa0]; vmovups ymm6,[rsp+0xc0]; vmovups ymm7,[rsp+0xe0]
 lea rsp,[rbp-0x50]; popfq; pop r11; pop r10; pop r9; pop r8; pop rdi; pop rsi; pop rdx; pop rcx; pop rax; pop rbp
 push rbp; mov rbp,rsp; push r15
 jmp vm_back
/* hook at the last step of the animation (RVA 0x51A870: finished frame -> skeleton), same 6 bytes. Any worker thread. */
.globl vm_fk_entry
vm_fk_entry:
 push rdi; push rsi; push rdx; push rcx; sub rsp,8
 call vm_fk
 add rsp,8; pop rcx; pop rdx; pop rsi; pop rdi
 push rbp; mov rbp,rsp; push r15
 jmp vm_fk_back
/* a character's finished frame is ready (RVA 0x4C56A0), before the body, the clothes and the drawing read it */
.globl vm_fin_entry
vm_fin_entry:
 push rdi; push rsi; push rdx; push rcx; sub rsp,8
 call vm_fin
 add rsp,8; pop rcx; pop rdx; pop rsi; pop rdi
 push rbp; mov rbp,rsp; push r15
 jmp vm_fin_back
/* the clothes of a character are about to be worked out (RVA 0x894FB40) */
.globl vm_cloth_entry
vm_cloth_entry:
 push rdi; push rsi; push rdx; push rcx; sub rsp,8
 call vm_cloth
 add rsp,8; pop rcx; pop rdx; pop rsi; pop rdi
 push rbp; mov rbp,rsp; push r15
 jmp vm_cloth_back
/* the game looks for the words of a label (RVA 0x1F6B340: esi = label): it looks first, only when it has none a mod is asked.
   Our jump sits 8 bytes in: another payload has its own at the start and comes back there. So first the three things already put on the stack come off again */
.globl vm_text_entry
vm_text_entry:
 pop r14; pop r15; pop rbp
 push rsi
 call 2f
 pop rdi; test rax,rax; jnz 1f
 sub rsp,8
 call vm_text
 add rsp,8
1: ret
2: push rbp; mov rbp,rsp; push r15; push r14; push r13; push r12; push rbx
 jmp vm_text_back + 7
/* the game is about to make a person (two commands) or a car: rdi = the command's cells. 1 = answered here, do not make it */
.macro SPAWN name, kind, back
.globl \name
\name:
 push rdi; mov esi,\kind
 call vm_spawn
 pop rdi; test eax,eax; jnz 1f
 push rbp; mov rbp,rsp; push r15
 jmp \back
1: ret
.endm
SPAWN vm_ped1_entry, 0, vm_ped1_back
SPAWN vm_ped2_entry, 0, vm_ped2_back
SPAWN vm_veh_entry, 1, vm_veh_back
/* a script of the game asked for a list of items / whether an item is blocked: the game answers first, then VISL looks at the answer. rdi = the command's cells */
.macro AFTER name, kind, back, one, two
.globl \name
\name:
 push rdi; sub rsp,0x60; mov rsi,rsp; mov edx,\kind
 call vm_shop_before
 mov rdi,[rsp+0x60]
 call 2f
 mov rdi,[rsp+0x60]; mov rsi,rsp; mov edx,\kind
 call vm_shop_after
 add rsp,0x68
 ret
2: push rbp; mov rbp,rsp; \one; \two
 jmp \back
.endm
AFTER vm_list_entry, 0, vm_list_back, "push r15", ""
AFTER vm_block_entry, 1, vm_block_back, "push rbx", "push rax"
/* the Settings menu has made the rows of a page (r12 = the page): now ours */
.globl vm_rows_entry
vm_rows_entry:
 mov rdi,r12
 call vm_rows
 mov edx,[r12+0x21c]
 jmp vm_rows_back
/* how loud is this radio station for its listeners (ebx; r15 = station): ours is silent */
.globl vm_quiet_entry
vm_quiet_entry:
 mov rax,r15; sub rax,[rip+vm_quiet_at]; cmp rax,[rip+vm_quiet_len]; jae 1f
 xor ebx,ebx
1: mov rax,[rbp-0x2b0]
 jmp vm_quiet_back
/* the shelves of a store (rack.h): a place where the player can do something, a choice on it, its words, the place is gone */
AFTER vm_rack1_entry, 2, vm_rack1_back, "push r15", ""
AFTER vm_rack2_entry, 3, vm_rack2_back, "push r15", ""
AFTER vm_rack3_entry, 4, vm_rack3_back, "push r14", ""
AFTER vm_rack4_entry, 5, vm_rack4_back, "push r15", ""
/* the clothes shops ask about an item (sell.h): on the list, can be worn (two commands), visible, unlocked, in stock */
AFTER vm_sell1_entry, 6, vm_sell1_back, "push r15", ""
AFTER vm_sell2_entry, 7, vm_sell2_back, "push r15", ""
AFTER vm_sell3_entry, 7, vm_sell3_back, "push r15", ""
AFTER vm_sell4_entry, 8, vm_sell4_back, "push rbx", "push rax"
AFTER vm_sell5_entry, 8, vm_sell5_back, "push rbx", "push rax"
AFTER vm_sell6_entry, 8, vm_sell6_back, "push rbx", "push rax"
/* a whole purchase: may it be, do it */
AFTER vm_pay1_entry, 9, vm_pay1_back, "push r15", ""
AFTER vm_pay2_entry, 10, vm_pay2_back, "push r15", ""
/* an item is being paid (rdi = the item, its number first; rsi = what went wrong): the game wants it unlocked. One of a mod: yes */
.globl vm_buy_entry
vm_buy_entry:
 push rdi; push rsi; sub rsp,8
 call vm_own_item
 add rsp,8; pop rsi; pop rdi
 test eax,eax; jnz 1f
 push rbp; mov rbp,rsp; push r15
 jmp vm_buy_back
1: ret
/* the same question as part of the whole check of a purchase (0x56C7D40; rdi = what is bought, its item at +0x18, rsi = what went wrong, rax = the list of unlocks): on to behind it for an item of a mod */
.globl vm_buy2_entry
vm_buy2_entry:
 push rax; push rdi; push rsi; sub rsp,8
 add rdi,0x18
 call vm_own_item
 mov ecx,eax
 add rsp,8; pop rsi; pop rdi; pop rax
 test ecx,ecx; jnz 1f
 mov cl,[rax+0x50]; mov r9d,[rax]
 jmp vm_buy2_back
1: mov [rbp-0x968],rdi; mov [rbp-0x960],rsi; mov rcx,rdi
 jmp vm_buy2_yes
/* and once more for a purchase by its number (0x56C86D0), that is what the button of the shops sends; the same registers, r12d = the item */
.globl vm_buy3_entry
vm_buy3_entry:
 push rax; push rdi; push rsi; sub rsp,8
 add rdi,0x18
 call vm_own_item
 mov ecx,eax
 add rsp,8; pop rsi; pop rdi; pop rax
 test ecx,ecx; jnz 1f
 mov cl,[rax+0x50]; mov r9d,[rax]
 jmp vm_buy3_back
1: mov [rbp-0x968],rdi; mov [rbp-0x960],rsi; mov rcx,rdi
 jmp vm_buy3_yes
/* the game's scripts ask for a save (hold.h): rdi = the command's cells; the pause menu's Save or Load was picked: rsi = the message. 1 = not now */
.macro HOLD name, kind, back, one
.globl \name
\name:
 push rdi; push rsi; sub rsp,8
 mov esi,\kind
 call vm_save_hold
 add rsp,8; pop rsi; pop rdi; test eax,eax; jnz 1f
 push rbp; mov rbp,rsp; \one
 jmp \back
1: ret
.endm
HOLD vm_hsave_entry, 0, vm_hsave_back, "push r15"
HOLD vm_hauto_entry, 1, vm_hauto_back, "push r14"
.globl vm_hpause_entry
vm_hpause_entry:
 push rdi; push rsi; sub rsp,8
 mov rdi,rsi
 call vm_pause_hold
 add rsp,8; pop rsi; pop rdi; test eax,eax; jnz 1f
 push rbp; mov rbp,rsp; push r14
 jmp vm_hpause_back
1: xor eax,eax
 ret
/* a window of a car is hit: the whole hit (rdi = the hit), may this piece be hit (rdi = car, esi = piece), the piece itself (rdi = piece, rsi = the hit) */
.globl vm_ghit_entry
vm_ghit_entry:
 push rdi
 call vm_glass_hit
 pop rdi; test eax,eax; jnz 1f
2: push rbp; mov rbp,rsp; push r15
 jmp vm_ghit_back
1: sub rsp,8
 call 2b
 add rsp,8
 jmp vm_glass_done
.globl vm_gmay_entry
vm_gmay_entry:
 push rdi; push rsi; sub rsp,8
 call 2f
 mov rdi,[rsp+16]; mov rsi,[rsp+8]; mov edx,eax
 call vm_glass_may
 add rsp,24
 ret
2: push rbp; mov rbp,rsp; push r15
 jmp vm_gmay_back
.globl vm_gpiece_entry
vm_gpiece_entry:
 push rdi; push rsi; push rdx
 call vm_glass_piece
 pop rdx; pop rsi; pop rdi
 push rbp; mov rbp,rsp; push rbx; push rax
 jmp vm_gpiece_back
/* a picture by its key (pict.h). Three places of the game: two calls of its own look-up (0x8D8E00), only the address of the call is changed; and the start of "is it there" */
.globl vm_pimg_entry
vm_pimg_entry:
 push rdi
 call vm_pict_find
 pop rdi; test rax,rax; jnz 1f
 jmp vm_pict_row
1: add rsp,8; mov rsi,rax
 jmp vm_pimg_ours
.globl vm_psize_entry
vm_psize_entry:
 push rdi
 call vm_pict_find
 pop rdi; test rax,rax; jnz 1f
 jmp vm_pict_row
1: add rsp,8; movq xmm1,rdx
 jmp vm_psize_ours
.globl vm_pthere_entry
vm_pthere_entry:
 push rdi; mov rdi,[rdi+8]
 call vm_pict_find
 pop rdi; test rax,rax; jnz 1f
 push rbp; mov rbp,rsp; push r15
 jmp vm_pthere_back
1: mov eax,1
 ret
/* metal of cars and the windscreen (bend.h): a jump at the start of one function, two calls whose address is changed */
.globl vm_bend_entry
vm_bend_entry: jmp vm_bend
.globl vm_bend_game
vm_bend_game:
 push rbp; mov rbp,rsp; push r15
 jmp vm_bend_back
.globl vm_plist_entry
vm_plist_entry: jmp vm_plist
.globl vm_plist_game
vm_plist_game:
 push rbp; mov rbp,rsp; push r15
 jmp vm_plist_back
.globl vm_route_entry
vm_route_entry: jmp vm_route
.globl vm_mevt_entry
vm_mevt_entry: mov rsi,r12
 jmp vm_mevt
.globl vm_mevt3_entry
vm_mevt3_entry: mov rsi,[rbp-0x120]
 jmp vm_mevt
.globl vm_mevt2_entry
vm_mevt2_entry: mov rsi,[rbp-0x100]
 jmp vm_mevt
.globl vm_mfill_entry
vm_mfill_entry: jmp vm_mfill
.globl vm_mtick_entry
vm_mtick_entry:
 cmp dword ptr [rip+mr_due],0; je 1f
 push rdi
 call vm_mtick
 pop rdi
1: push rbp; mov rbp,rsp; push r15
 jmp vm_mtick_back
.globl vm_mshow_entry
vm_mshow_entry:
 cmp dword ptr [rip+mr_vis_on],0; je vm_mshow_game
 jmp vm_mshow
.globl vm_mshow_game
vm_mshow_game:
 push rbp; mov rbp,rsp; push r15
 jmp vm_mshow_back
.globl vm_thrown_entry
vm_thrown_entry: jmp vm_thrown
.globl sceKernelStat
.type sceKernelStat,@function
sceKernelStat: jmp qword ptr [rip + vm_imp + 320]
.globl sceKernelOpen
.type sceKernelOpen,@function
sceKernelOpen: jmp qword ptr [rip + vm_imp + 328]
.globl sceKernelPread
.type sceKernelPread,@function
sceKernelPread: jmp qword ptr [rip + vm_imp + 336]
.globl pipe
.type pipe,@function
pipe: jmp qword ptr [rip + vm_imp + 344]
.globl sceKernelRead
.type sceKernelRead,@function
sceKernelRead: jmp qword ptr [rip + vm_imp + 352]
.globl sceKernelWrite
.type sceKernelWrite,@function
sceKernelWrite: jmp qword ptr [rip + vm_imp + 360]
.globl sceKernelClose
.type sceKernelClose,@function
sceKernelClose: jmp qword ptr [rip + vm_imp + 368]
.globl sceMouseInit
.p2align 4
sceMouseInit: jmp qword ptr [rip + vm_imp + 376]
.globl sceMouseOpen
.p2align 4
sceMouseOpen: jmp qword ptr [rip + vm_imp + 384]
.globl sceMouseRead
.p2align 4
sceMouseRead: jmp qword ptr [rip + vm_imp + 392]
.globl sceUserServiceGetInitialUser
.p2align 4
sceUserServiceGetInitialUser: jmp qword ptr [rip + vm_imp + 400]
/* a watched command of the game (watch.h): sixteen pieces of 16 bytes, rdi = its cells */
.balign 16
.globl vm_watch_entry
vm_watch_entry:
.set k,0
.rept 16
.balign 16
 mov esi,k
 jmp vm_watch_run
.set k,k+1
.endr
/* the phone's scripts tell a screen that a field is new (prow.h): the game's own command first, then us; rdi = its cells */
.globl vm_field_entry
vm_field_entry:
 push rdi
 call 1f
 pop rdi
 jmp vm_field
1: push rbp; mov rbp,rsp; push r15
 jmp vm_field_back

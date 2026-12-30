/* image at RVA 0xF000000 of the game, moved by the payload (relocation list) */
ENTRY(vm_entry)
vm_back = 0xF8ECA6;
vm_fk_back = 0x51A876;
vm_fin_back = 0x4C56A6;
vm_cloth_back = 0x894FB46;
vm_text_back = 0x1F6B346;
vm_ped1_back = 0x6C3A546;
vm_ped2_back = 0x6C59CB6;
vm_veh_back = 0x6D98BF6;
vm_list_back = 0x6BF4AE6;
vm_block_back = 0x6BF1226;
vm_quiet_back = 0x6D9CE0;
vm_rows_back = 0x52BF07D;
vm_rack1_back = 0x6C9F056;
vm_rack2_back = 0x6C9E186;
vm_rack3_back = 0x6CA17B6;
vm_rack4_back = 0x6C9F656;
vm_sell1_back = 0x6BF71A6;
vm_sell2_back = 0x6BB8EB6;
vm_sell3_back = 0x6BB0B96;
vm_sell4_back = 0x6D56226;
vm_sell5_back = 0x6D56426;
vm_sell6_back = 0x6D56526;
vm_buy_back = 0x56CBAF6;
vm_pay1_back = 0x6BE23E6;
vm_pay2_back = 0x6BDF9D6;
vm_field_back = 0x6D604F6;
vm_hsave_back = 0x6BD1956;
vm_hauto_back = 0x6CC5EF6;
vm_hpause_back = 0x51D0CA6;
vm_buy2_back = 0x56C7E18;
vm_buy2_yes = 0x56C7FA1;
vm_buy3_back = 0x56C886F;
vm_buy3_yes = 0x56C8CCC;
vm_ghit_back = 0x177B526;
vm_gmay_back = 0x1770C56;
vm_gpiece_back = 0x4050696;
vm_pict_row = 0x8D8E00;
vm_pimg_ours = 0x2402FB8;
vm_psize_ours = 0x32621AF;
vm_pthere_back = 0x3368C96;
vm_bend_back = 0x2272126;
vm_plist_back = 0x843C226;
vm_mtick_back = 0x6D56766;
vm_mshow_back = 0x528D906;
SECTIONS {
  . = 0xF000000;
  .shared : { KEEP(*(.shared)) }
  .text : ALIGN(4096) { KEEP(*(.text.entry)) *(.text .text.*) }
  .rodata : ALIGN(64) { *(.rodata .rodata.*) }
  .data.rel.ro : { KEEP(*(.data.rel.ro.vm_exports)) *(.data.rel.ro .data.rel.ro.*) }
  .init_array : { __init_start = .; KEEP(*(.init_array .init_array.* .ctors .ctors.*)) __init_end = .; }
  .got : { *(.got .got.plt) }
  .data : { *(.data .data.*) }
  .bss : { *(.bss .bss.*) *(COMMON) }
  vm_end = .;
  .rela.dyn : { *(.rela.*) }   /* from here on: only for build.py, not in the game */
  .dynsym : { *(.dynsym) }
  .dynstr : { *(.dynstr) }
  .hash : { *(.hash) }
  .gnu.hash : { *(.gnu.hash) }
  .dynamic : { *(.dynamic) }
  /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
ASSERT(vm_end < 0xF000000 + vm_max - 0x100, "image too big")   /* vm_max: build.py, VM_SIZE on the console */

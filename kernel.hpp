#include "control.hpp"
// Minimal freestanding x86 Multiboot compiler. No hosted runtime is linked.
int kernel_command(vector<string> a){
 bool run=a[0]=="kernel"&&a.size()==4&&a[1]=="-r";
 if(a[0]=="compile") {if(a.size()!=4)throw runtime_error("Usage: zl compile source target --freestanding");}
 else if(a.size()!=3&&!run)throw runtime_error("Usage: zl kernel [-r] source target");
 fs::path src=a[run?2:1],out=fs::absolute(a[run?3:2]);
 if(fs::exists(out)&&fs::equivalent(src,out))throw runtime_error("Target is source");
 KGen g(expand_source(src)); string code=g.compile(),data=g.data;
 fs::create_directories(out.parent_path());string base=out.string()+".zl-kernel";if(fs::exists(base+".s")||fs::exists(base+".o")||fs::exists(base+".ld"))throw runtime_error("Temporary path exists");
 {ofstream f(base+".s");f<<".section .multiboot,\"a\"\n.align 4\n.long 0x1badb002, 0, -0x1badb002\n.section .text\n.code32\n.globl _start\n_start:\ncli\nmov $stack_top, %esp\n"<<"cld\ncall k_clear\ncall kfn_kernel_main\n2: hlt\njmp 2b\n.section .bss\n.align 16\n.skip 16384\nstack_top:\n"<<".section .text\n"<<code<<".section .data\n"<<data<<R"ASM(
.section .text
k_char:
 pushal
 mov k_pos,%edi
 cmp $10,%al
 jne 1f
 mov %edi,%eax
 xor %edx,%edx
 mov $80,%ecx
 div %ecx
 inc %eax
 imul $80,%eax,%edi
 jmp 2f
1: mov $15,%ah
 mov %ax,0xb8000(,%edi,2)
 inc %edi
2: cmp $2000,%edi
 jb 3f
 cld
 mov $0xb80a0,%esi
 mov $0xb8000,%edi
 mov $1920,%ecx
 rep movsw
 mov $0x0f20,%ax
 mov $80,%ecx
 rep stosw
 mov $1920,%edi
3: mov %edi,k_pos
 popal
 ret
k_clear:
 pushal
 cld
 mov $0xb8000,%edi
 mov $2000,%ecx
 mov $0x0f20,%ax
 rep stosw
 movl $0,k_pos
 popal
 ret
k_print:
 pushal
 mov %eax,%esi
1: movzbl (%esi),%eax
 test %eax,%eax
 jz 2f
 call k_char
 inc %esi
 jmp 1b
2: popal
 ret
k_num:
 pushal
 test %eax,%eax
 jns 1f
 push %eax
 mov $45,%eax
 call k_char
 pop %eax
 neg %eax
1: xor %ecx,%ecx
 mov $10,%ebx
2: xor %edx,%edx
 div %ebx
 push %edx
 inc %ecx
 test %eax,%eax
 jnz 2b
3: pop %eax
 add $48,%eax
 call k_char
 loop 3b
 popal
 ret
k_equal:
 push %esi
 push %edi
 mov %eax,%esi
 mov %ecx,%edi
1: movb (%esi),%al
 cmpb (%edi),%al
 jne 2f
 inc %esi
 inc %edi
 test %al,%al
 jnz 1b
 mov $1,%eax
 jmp 3f
2: xor %eax,%eax
3: pop %edi
 pop %esi
 ret
k_isanum:
 mov %eax,%edx
 cmpb $0,(%edx)
 je 3f
1: movb (%edx),%cl
 test %cl,%cl
 jz 2f
 cmp $48,%cl
 jb 3f
 cmp $57,%cl
 ja 3f
 inc %edx
 jmp 1b
2: mov $1,%eax
 ret
3: xor %eax,%eax
 ret
k_isaletter:
 mov %eax,%edx
 cmpb $0,(%edx)
 je 3f
1: movb (%edx),%cl
 test %cl,%cl
 jz 2f
 or $32,%cl
 cmp $97,%cl
 jb 3f
 cmp $122,%cl
 ja 3f
 inc %edx
 jmp 1b
2: mov $1,%eax
 ret
3: xor %eax,%eax
 ret
k_input:
 pushal
 mov %eax,%edi
 xor %ebx,%ebx
 xor %esi,%esi
 mov k_pos,%eax
 mov %eax,k_origin
 call k_cursor

k_wait:
 inb $0x64,%al
 test $1,%al
 jz k_wait
 mov %al,%ah
 inb $0x60,%al
 test $32,%ah
 jnz k_wait
 cmp $0xe0,%al
 je k_extended
 cmp $0xe1,%al
 je k_wait
 cmpb $0,k_ext
 jne k_special
 cmp $42,%al
 je k_shift_on
 cmp $54,%al
 je k_shift_on
 cmp $170,%al
 je k_shift_off
 cmp $182,%al
 je k_shift_off
 cmp $58,%al
 je k_caps
 cmp $28,%al
 je k_done
 cmp $14,%al
 je k_back
 cmp $15,%al
 je k_tab
 cmp $58,%al
 jae k_wait
 movzbl %al,%eax
 movzbl k_keys(%eax),%edx
 test %edx,%edx
 jz k_wait
 cmp $97,%edx
 jb k_symbol
 cmp $122,%edx
 ja k_symbol
 mov k_shift,%cl
 xor k_cap,%cl
 test %cl,%cl
 jz k_insert
 sub $32,%edx
 jmp k_insert

k_symbol:
 cmpb $0,k_shift
 je k_insert
 movzbl k_shiftkeys(%eax),%edx
 jmp k_insert

k_tab:
 mov $32,%edx

k_insert:
 cmp $255,%ebx
 jae k_wait
 push %edi
 push %esi
 lea (%edi,%ebx),%edi
 mov %ebx,%ecx
 sub %esi,%ecx
 jz 1f
 lea -1(%edi),%esi
 std
 rep movsb
 cld
1:
 pop %esi
 pop %edi
 mov %dl,(%edi,%esi)
 inc %esi
 inc %ebx
 jmp k_redraw

k_back:
 test %esi,%esi
 jz k_wait
 dec %esi

k_delete:
 cmp %ebx,%esi
 jae k_wait
 push %edi
 push %esi
 lea (%edi,%esi),%edi
 lea 1(%edi),%esi
 mov %ebx,%ecx
 sub (%esp),%ecx
 dec %ecx
 cld
 rep movsb
 pop %esi
 pop %edi
 dec %ebx
 jmp k_redraw

k_extended:
 movb $1,k_ext
 jmp k_wait

k_special:
 movb $0,k_ext
 cmp $75,%al
 je k_left
 cmp $77,%al
 je k_right
 cmp $71,%al
 je k_home
 cmp $79,%al
 je k_end
 cmp $83,%al
 je k_delete
 cmp $72,%al
 je k_history
 cmp $80,%al
 je k_empty
 jmp k_wait

k_left:
 test %esi,%esi
 jz k_wait
 dec %esi
 jmp k_redraw

k_right:
 cmp %ebx,%esi
 jae k_wait
 inc %esi
 jmp k_redraw

k_home:
 xor %esi,%esi
 jmp k_redraw

k_end:
 mov %ebx,%esi
 jmp k_redraw

k_history:
 push %edi
 mov $k_previous,%esi
 mov $256,%ecx
 cld
 rep movsb
 pop %edi
 mov k_previous_len,%ebx
 mov %ebx,%esi
 jmp k_redraw

k_empty:
 xor %ebx,%ebx
 xor %esi,%esi
 jmp k_redraw

k_shift_on:
 movb $1,k_shift
 jmp k_wait

k_shift_off:
 movb $0,k_shift
 jmp k_wait

k_caps:
 xorb $1,k_cap
 jmp k_wait

k_redraw:
 mov k_origin,%eax
 add %ebx,%eax
 cmp $2000,%eax
 jb 2f
 pushal
 mov $0xb80a0,%esi
 mov $0xb8000,%edi
 mov $1920,%ecx
 cld
 rep movsw
 mov $0x0f20,%ax
 mov $80,%ecx
 rep stosw
 subl $80,k_origin
 popal
 jmp k_redraw

2:
 pushal
 mov k_origin,%edx
 xor %ecx,%ecx
3:
 cmp %ebx,%ecx
 jae 4f
 movb (%edi,%ecx),%al
 mov $15,%ah
 mov %ax,0xb8000(,%edx,2)
 inc %edx
 inc %ecx
 jmp 3b
4:
 cmp k_drawn,%ecx
 jae 5f
 cmp $2000,%edx
 jae 5f
 movw $0x0f20,0xb8000(,%edx,2)
 inc %edx
 inc %ecx
 jmp 4b
5:
 mov %ebx,k_drawn
 mov k_origin,%eax
 add %esi,%eax
 mov %eax,k_pos
 call k_cursor
 popal
 jmp k_wait

k_done:
 movb $0,(%edi,%ebx)
 pushal
 mov %edi,%esi
 mov $k_previous,%edi
 lea 1(%ebx),%ecx
 cld
 rep movsb
 mov %ebx,k_previous_len
 popal
 mov k_origin,%eax
 add %ebx,%eax
 mov %eax,k_pos
 movl $0,k_drawn
 mov $10,%eax
 call k_char
 call k_cursor
 popal
 ret

k_cursor:
 pushal
 mov k_pos,%ebx
 mov $0x3d4,%dx
 mov $14,%al
 outb %al,%dx
 inc %dx
 mov %bh,%al
 outb %al,%dx
 dec %dx
 mov $15,%al
 outb %al,%dx
 inc %dx
 mov %bl,%al
 outb %al,%dx
 popal
 ret

.section .data
.align 4
k_pos: .long 0
k_origin: .long 0
k_drawn: .long 0
k_previous_len: .long 0
k_previous: .zero 256
k_ext: .byte 0
k_shift: .byte 0
k_cap: .byte 0
k_keys: .byte 0,0,49,50,51,52,53,54,55,56,57,48,45,61,0,0,113,119,101,114,116,121,117,105,111,112,91,93,0,0,97,115,100,102,103,104,106,107,108,59,39,96,0,92,122,120,99,118,98,110,109,44,46,47,0,0,0,32
k_shiftkeys: .byte 0,0,33,64,35,36,37,94,38,42,40,41,95,43,0,0,113,119,101,114,116,121,117,105,111,112,123,125,0,0,97,115,100,102,103,104,106,107,108,58,34,126,0,124,122,120,99,118,98,110,109,60,62,63,0,0,0,32
)ASM";}
 {ofstream f(base+".ld");f<<"ENTRY(_start)\nPHDRS { text PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); }\nSECTIONS { . = 1M; .multiboot : { KEEP(*(.multiboot)) } :text .text : { *(.text*) } :text . = ALIGN(4096); .data : { *(.data*) } :data .bss : { *(.bss*) } :data }\n";}
 #ifdef __APPLE__
 string assembler="clang -target i386-unknown-none-elf -c", linker="ld.lld -m elf_i386";
 for(auto prefix:{"/opt/homebrew/opt/i686-elf-binutils/bin/","/usr/local/opt/i686-elf-binutils/bin/","/opt/homebrew/bin/","/usr/local/bin/"}){
  fs::path tool=fs::path(prefix)/"i686-elf-as",ld=fs::path(prefix)/"i686-elf-ld";
  if(fs::exists(tool)&&fs::exists(ld)){assembler=q(tool.string())+" --32";linker=q(ld.string())+" -m elf_i386";break;}
 }
 if(linker=="ld.lld -m elf_i386")for(auto path:{"/opt/homebrew/opt/lld/bin/ld.lld","/usr/local/opt/lld/bin/ld.lld","/opt/homebrew/opt/llvm/bin/ld.lld","/usr/local/opt/llvm/bin/ld.lld"})if(fs::exists(path)){linker=q(path)+" -m elf_i386";break;}
#else
 string assembler="as --32",linker="ld -m elf_i386";
#endif
 int r=cmd(assembler+" "+q(base+".s")+" -o "+q(base+".o"));if(!r)r=cmd(linker+" -T "+q(base+".ld")+" "+q(base+".o")+" -o "+q(out.string()));for(auto ext:{".s",".o",".ld"})fs::remove(base+ext);if(!r&&run)r=cmd("qemu-system-i386 -kernel "+q(out.string()));return r;
}

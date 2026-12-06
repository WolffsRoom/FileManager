/* vita-elf-create appends import and module metadata to the first LOAD
   segment. Skip the next boundary when it would leave too little room. */
SECTIONS
{
  . = (ALIGN(0x10000) - . < 0x4000) ? ALIGN(0x10000) + 0x10 : .;
}
INSERT AFTER .eh_frame;

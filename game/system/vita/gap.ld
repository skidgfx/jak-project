/* vita-elf-create needs up to 8 kB of free addresses after the code for its own data. */
SECTIONS
{
  .vita_gap (NOLOAD) : { }
  . = . + 0x2000;
}
INSERT BEFORE .init_array;

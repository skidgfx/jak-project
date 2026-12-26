/* vita-elf-create needs up to 4 kB of free addresses after the code for its own data. */
SECTIONS
{
  .vita_gap (NOLOAD) : { }
  . = . + 0x1000;
}
INSERT BEFORE .init_array;

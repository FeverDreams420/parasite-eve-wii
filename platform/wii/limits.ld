/* Static data must stay inside MEM1 (24 MB), with room for the framebuffer and the
 * first heap blocks. Without this check an oversized build links and then hangs. */
ASSERT(__bss_end <= 0x81600000, "static data does not fit in MEM1")

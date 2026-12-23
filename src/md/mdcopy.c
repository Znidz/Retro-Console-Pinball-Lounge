/* mdcopy.c - the calls of a copy of the Mega Drive (mdecho.h, copies.sh) */
#include "mdecho.h"

const MdCopy md_copy = { md_open, md_close, md_set_pad, md_run_silent, md_state_load, md_ram16, md_ram_write16, mdt_lines };

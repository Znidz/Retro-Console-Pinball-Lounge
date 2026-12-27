/*
 * ag_build.h - how mGBA is built here, put before each of its files (-include): the Game Boy Advance alone, no window, no threads, no files of
 * its own. Its sound buffer has the same functions as the Mega Drive's (Genesis Plus GX has a changed copy of blip_buf): other names.
 */
#ifndef PB_AG_BUILD_H
#define PB_AG_BUILD_H
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define M_CORE_GBA
#define MINIMAL_CORE 2
#define DISABLE_THREADING
#define BUILD_STATIC
#define HAVE_STRDUP 1
#define HAVE_STRNDUP 1
#define HAVE_LOCALTIME_R 1
#define HAVE_LOCALE 1
#define HAVE_NEWLOCALE 1
#define HAVE_FREELOCALE 1
#define HAVE_USELOCALE 1
#define HAVE_SETLOCALE 1
#define strlcpy ag_strlcpy
#define blip_add_delta ag_blip_add_delta
#define blip_add_delta_fast ag_blip_add_delta_fast
#define blip_clear ag_blip_clear
#define blip_clocks_needed ag_blip_clocks_needed
#define blip_delete ag_blip_delete
#define blip_end_frame ag_blip_end_frame
#define blip_new ag_blip_new
#define blip_read_samples ag_blip_read_samples
#define blip_samples_avail ag_blip_samples_avail
#define blip_set_rates ag_blip_set_rates
#endif

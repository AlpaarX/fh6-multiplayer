#pragma once
/* Native record identity, with one optional private presentation extension.
 * The extension must accept only rows it retains and can restore. */
static int (*gf_row_extension)(void *row);
static int gf_row_native(void *row)
{
    return row && (*(uintptr_t *)row==gf_image+0x6E25248 ||
                   (gf_row_extension && gf_row_extension(row)));
}

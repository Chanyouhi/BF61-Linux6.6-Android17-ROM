// SPDX-License-Identifier: GPL-2.0
/*
 * Famue BF61 Zero-UART Live Early Framebuffer Console
 * Prints every printk() from t=0.000s directly onto the 480x800 LK framebuffer
 * (all 3 triple-buffers at 0x7eed0000 / 0x7f047000 / 0x7f1be000) using font_vga_8x16.
 * Top 16px color bar identifies active LK buffer: RED=buf0, GREEN=buf1, YELLOW=buf2.
 */
#include <linux/console.h>
#include <linux/font.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/spinlock.h>
#include <asm/early_ioremap.h>

#define BF61_FB_PHYS   0x7eed0000UL
#define BF61_FB_TOTAL  0x00530000UL
#define BF61_W         480
#define BF61_H         800
#define BF61_FRAME_SZ  (BF61_W * BF61_H * 4UL)  /* 0x177000 */
#define BF61_COLS      (BF61_W / 8)             /* 60 cols */
#define BF61_ROWS      ((BF61_H / 16) - 1)      /* 49 text rows (row 0 = color ID bar) */

static const unsigned long bf61_buf_offs[3] = { 0x0, BF61_FRAME_SZ, BF61_FRAME_SZ * 2 };
static const u32 bf61_buf_colors[3] = { 0xFF000000U, 0xFF000000U, 0xFF000000U }; /* R, G, Y */

static int bf61_fb_mode;          /* 0=paused, 1=early_ioremap, 2=ioremap_wc */
static u8 __iomem *bf61_fb_base;  /* valid in mode 2 */
static int cur_col, cur_row;
static DEFINE_RAW_SPINLOCK(bf61_fb_lock);

static void bf61_clear_row_early(int row)
{
	unsigned long y_off = (unsigned long)(row + 1) * 16UL * BF61_W * 4UL;
	unsigned long strip_sz = 16UL * BF61_W * 4UL; /* 30,720 bytes < 256KB */
	int b, i;

	for (b = 0; b < 3; b++) {
		u32 *p = early_ioremap(BF61_FB_PHYS + bf61_buf_offs[b] + y_off, strip_sz);
		if (p) {
			for (i = 0; i < 16 * BF61_W; i++)
				p[i] = 0xFF000000U;
			early_iounmap(p, strip_sz);
		}
	}
}

static void bf61_clear_row_late(int row)
{
	unsigned long y_off = (unsigned long)(row + 1) * 16UL * BF61_W * 4UL;
	int b, i;

	for (b = 0; b < 3; b++) {
		u32 __iomem *p = (u32 __iomem *)(bf61_fb_base + bf61_buf_offs[b] + y_off);
		for (i = 0; i < 16 * BF61_W; i++)
			writel_relaxed(0xFF000000U, &p[i]);
	}
}

static void bf61_draw_char_into(u32 *strip, int col, unsigned char c)
{
	const u8 *glyph = (const u8 *)font_vga_8x16.data + (unsigned int)c * 16;
	int y, x;

	for (y = 0; y < 16; y++) {
		u8 bits = glyph[y];
		u32 *dst = strip + y * BF61_W + col * 8;
		for (x = 0; x < 8; x++)
			dst[x] = (bits & (0x80 >> x)) ? 0xFFFFFFFFU : 0xFF000000U;
	}
}

static void bf61_draw_char_late(int row, int col, unsigned char c)
{
	const u8 *glyph = (const u8 *)font_vga_8x16.data + (unsigned int)c * 16;
	unsigned long y_off = (unsigned long)(row + 1) * 16UL * BF61_W * 4UL;
	int b, y, x;

	for (b = 0; b < 3; b++) {
		u32 __iomem *strip = (u32 __iomem *)(bf61_fb_base + bf61_buf_offs[b] + y_off);
		for (y = 0; y < 16; y++) {
			u8 bits = glyph[y];
			u32 __iomem *dst = strip + y * BF61_W + col * 8;
			for (x = 0; x < 8; x++)
				writel_relaxed((bits & (0x80 >> x)) ? 0xFFFFFFFFU : 0xFF000000U, &dst[x]);
		}
	}
}

static void bf61_next_line(void)
{
	cur_col = 0;
	cur_row++;
	if (cur_row >= BF61_ROWS)
		cur_row = 0;
	if (bf61_fb_mode == 1)
		bf61_clear_row_early(cur_row);
	else if (bf61_fb_mode == 2)
		bf61_clear_row_late(cur_row);
}

static void bf61_con_write(struct console *con, const char *s, unsigned int count)
{
	unsigned long flags;
	unsigned int i;

	if (bf61_fb_mode == 0)
		return;

	raw_spin_lock_irqsave(&bf61_fb_lock, flags);
	if (bf61_fb_mode == 1) {
		/* Batch per row so we only early_ioremap once per line segment */
		unsigned long strip_sz = 16UL * BF61_W * 4UL;
		u32 *strips[3] = { NULL, NULL, NULL };
		int mapped_row = -1;
		int b;

		for (i = 0; i < count; i++) {
			unsigned char c = s[i];
			if (c == '\r')
				continue;
			if (c == '\n') {
				if (mapped_row >= 0) {
					for (b = 0; b < 3; b++)
						if (strips[b]) { early_iounmap(strips[b], strip_sz); strips[b] = NULL; }
					mapped_row = -1;
				}
				bf61_next_line();
				continue;
			}
			if (c < 32 || c > 126)
				c = '?';
			if (mapped_row != cur_row) {
				unsigned long y_off = (unsigned long)(cur_row + 1) * 16UL * BF61_W * 4UL;
				for (b = 0; b < 3; b++)
					strips[b] = early_ioremap(BF61_FB_PHYS + bf61_buf_offs[b] + y_off, strip_sz);
				mapped_row = cur_row;
			}
			for (b = 0; b < 3; b++)
				if (strips[b])
					bf61_draw_char_into(strips[b], cur_col, c);
			cur_col++;
			if (cur_col >= BF61_COLS) {
				for (b = 0; b < 3; b++)
					if (strips[b]) { early_iounmap(strips[b], strip_sz); strips[b] = NULL; }
				mapped_row = -1;
				bf61_next_line();
			}
		}
		if (mapped_row >= 0) {
			for (b = 0; b < 3; b++)
				if (strips[b]) early_iounmap(strips[b], strip_sz);
		}
	} else if (bf61_fb_mode == 2 && bf61_fb_base) {
		for (i = 0; i < count; i++) {
			unsigned char c = s[i];
			if (c == '\r')
				continue;
			if (c == '\n') {
				bf61_next_line();
				continue;
			}
			if (c < 32 || c > 126)
				c = '?';
			bf61_draw_char_late(cur_row, cur_col, c);
			cur_col++;
			if (cur_col >= BF61_COLS)
				bf61_next_line();
		}
	}
	raw_spin_unlock_irqrestore(&bf61_fb_lock, flags);
}

static struct console bf61_early_con = {
	.name  = "bf61fb",
	.write = bf61_con_write,
	.flags = CON_PRINTBUFFER | CON_ENABLED | CON_BOOT | CON_ANYTIME,
	.index = -1,
};

void __init bf61_earlyfb_init(void)
{
	/* Clear all 3 buffers to black and draw 16px color ID bar on row 0 (R=buf0, G=buf1, Y=buf2) */
	unsigned long chunk = 0x20000UL; /* 128KB safe chunk */
	int b;

	for (b = 0; b < 3; b++) {
		unsigned long off;
		for (off = 0; off < BF61_FRAME_SZ; off += chunk) {
			unsigned long len = min(chunk, BF61_FRAME_SZ - off);
			u32 *p = early_ioremap(BF61_FB_PHYS + bf61_buf_offs[b] + off, len);
			if (p) {
				unsigned long j;
				for (j = 0; j < len / 4; j++)
					p[j] = 0xFF000000U;
				early_iounmap(p, len);
			}
		}
		/* Top 16 rows color-ID strip */
		{
			unsigned long bar_sz = 16UL * BF61_W * 4UL;
			u32 *p = early_ioremap(BF61_FB_PHYS + bf61_buf_offs[b], bar_sz);
			if (p) {
				int j;
				for (j = 0; j < 16 * BF61_W; j++)
					p[j] = bf61_buf_colors[b];
				early_iounmap(p, bar_sz);
			}
		}
	}
	cur_col = 0;
	cur_row = 0;
	bf61_fb_mode = 1;
	register_console(&bf61_early_con);
	pr_info("[BF61-FB] Early 8x16 live console ACTIVE (mode=early_ioremap)!\n");
}

void __init bf61_earlyfb_pause(void)
{
	pr_info("[BF61-FB] Pausing for early_ioremap_reset -> mm_core_init...\n");
	bf61_fb_mode = 0;
}

void __init bf61_earlyfb_switch_late(void)
{
	bf61_fb_base = ioremap_wc(BF61_FB_PHYS, BF61_FB_TOTAL);
	if (bf61_fb_base) {
		bf61_fb_mode = 2;
		pr_info("[BF61-FB] Permanent ioremap_wc ACTIVE @ %px!\n", bf61_fb_base);
	}
}

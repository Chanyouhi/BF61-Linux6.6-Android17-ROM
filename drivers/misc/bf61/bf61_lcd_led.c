// SPDX-License-Identifier: GPL-2.0
/*
 * Famue BF61 /sys/class/leds/lcd-backlight bridge (0..255 -> pwm-backlight)
 *
 * Android's lights HAL writes 0..255 to /sys/class/leds/lcd-backlight/brightness.
 * This tiny bridge forwards writes cleanly to the kernel pwm-backlight device.
 */
#include <linux/backlight.h>
#include <linux/leds.h>
#include <linux/module.h>

static struct led_classdev bf61_lcd_led;

static void bf61_lcd_led_set(struct led_classdev *cdev,
			     enum led_brightness value)
{
	struct backlight_device *bd;
	int max_bl, target;

	bd = backlight_device_get_by_name("backlight");
	if (!bd)
		return;

	max_bl = bd->props.max_brightness;
	if (max_bl <= 0)
		max_bl = 255;

	if (value == 0)
		target = 0;
	else
		target = (value * max_bl + 127) / 255;
	if (value > 0 && target == 0)
		target = 1;
	if (target > max_bl)
		target = max_bl;

	bd->props.brightness = target;
	bd->props.power = (target == 0) ? FB_BLANK_POWERDOWN : FB_BLANK_UNBLANK;
	backlight_update_status(bd);
	put_device(&bd->dev);
}

static int __init bf61_lcd_led_init(void)
{
	bf61_lcd_led.name = "lcd-backlight";
	bf61_lcd_led.max_brightness = 255;
	bf61_lcd_led.brightness = 180;
	bf61_lcd_led.brightness_set = bf61_lcd_led_set;
	return led_classdev_register(NULL, &bf61_lcd_led);
}

static void __exit bf61_lcd_led_exit(void)
{
	led_classdev_unregister(&bf61_lcd_led);
}

late_initcall(bf61_lcd_led_init);
module_exit(bf61_lcd_led_exit);
MODULE_DESCRIPTION("BF61 lcd-backlight LED class bridge for Android Lights HAL");
MODULE_LICENSE("GPL");

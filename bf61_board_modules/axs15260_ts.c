// SPDX-License-Identifier: GPL-2.0
/*
 * AXS15260 I2C Touchscreen Driver (Mainline Linux 6.6 port for Famue BF61)
 * 5-point Type-B Multi-Touch, 480x800 TDDI (shares firmware & reset with LK display).
 */
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/input.h>
#include <linux/input/mt.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#define AXS_MAX_POINTS   5
#define AXS_BUF_LEN      (2 + AXS_MAX_POINTS * 6)
#define AXS_MAX_X        480
#define AXS_MAX_Y        800

extern void bf61_tddi_register_ts_cb(void (*pre_reset)(void *),
				      void (*post_reset)(void *),
				      void *data);

struct axs15260_ts {
	struct i2c_client *client;
	struct input_dev *input_dev;
	struct regulator *vdd;
	struct mutex lock;
	unsigned long active_slots;
	bool irq_disabled;
};

static int axs15260_read_bytes(struct axs15260_ts *ts, u8 *buf, u16 len)
{
	struct i2c_msg msg = {
		.addr = ts->client->addr,
		.flags = I2C_M_RD,
		.len = len,
		.buf = buf,
	};
	int ret;

	mutex_lock(&ts->lock);
	ret = i2c_transfer(ts->client->adapter, &msg, 1);
	mutex_unlock(&ts->lock);
	return (ret == 1) ? 0 : (ret < 0 ? ret : -EIO);
}

static void axs15260_report(struct axs15260_ts *ts, const u8 *buf)
{
	unsigned long seen_slots = 0;
	int i, point_num;

	if (buf[0] != 0x00 || (buf[1] & 0xF0) != 0x00)
		return;

	point_num = buf[1] & 0x0F;
	if (point_num > AXS_MAX_POINTS)
		point_num = AXS_MAX_POINTS;
	if (point_num == 0 && !ts->active_slots)
		return;

	for (i = 0; i < point_num; i++) {
		const u8 *p = &buf[2 + i * 6];
		u8 event = p[0] >> 6;
		u16 x = ((p[0] & 0x0F) << 8) | p[1];
		u8 id = p[2] >> 4;
		u16 y = ((p[2] & 0x0F) << 8) | p[3];
		u8 weight = p[4];
		u8 area = p[5] >> 4;

		if (p[2] >= 0x50 || id >= AXS_MAX_POINTS)
			continue;

		input_mt_slot(ts->input_dev, id);
		if (event == 0 || event == 2) {
			dev_dbg(&ts->client->dev,
					     "touch ev=%u id=%u x=%u y=%u\n",
					     event, id, x, y);
			input_mt_report_slot_state(ts->input_dev, MT_TOOL_FINGER, true);
			input_report_abs(ts->input_dev, ABS_MT_POSITION_X, x);
			input_report_abs(ts->input_dev, ABS_MT_POSITION_Y, y);
			input_report_abs(ts->input_dev, ABS_MT_TOUCH_MAJOR, area ? area : 1);
			input_report_abs(ts->input_dev, ABS_MT_PRESSURE, weight ? weight : 1);
			__set_bit(id, &seen_slots);
		} else {
			input_mt_report_slot_state(ts->input_dev, MT_TOOL_FINGER, false);
		}
	}

	for (i = 0; i < AXS_MAX_POINTS; i++) {
		if (test_bit(i, &ts->active_slots) && !test_bit(i, &seen_slots)) {
			input_mt_slot(ts->input_dev, i);
			input_mt_report_slot_state(ts->input_dev, MT_TOOL_FINGER, false);
		}
	}
	ts->active_slots = seen_slots;

	input_report_key(ts->input_dev, BTN_TOUCH, seen_slots != 0);
	input_sync(ts->input_dev);
}

static irqreturn_t axs15260_irq_handler(int irq, void *dev_id)
{
	struct axs15260_ts *ts = dev_id;
	u8 buf[AXS_BUF_LEN];

	memset(buf, 0xFF, sizeof(buf));
	if (axs15260_read_bytes(ts, buf, sizeof(buf)) == 0)
		axs15260_report(ts, buf);
	return IRQ_HANDLED;
}


static void axs15260_pre_reset(void *data)
{
	struct axs15260_ts *ts = data;

	if (!ts->irq_disabled) {
		disable_irq(ts->client->irq);
		ts->irq_disabled = true;
	}
}

static void axs15260_post_reset(void *data)
{
	struct axs15260_ts *ts = data;
	u8 buf[AXS_BUF_LEN];

	/* Drain any latched TP_INT after TDDI reset so falling-edge IRQ cannot stick */
	msleep(30);
	axs15260_read_bytes(ts, buf, sizeof(buf));
	if (ts->irq_disabled) {
		ts->irq_disabled = false;
		enable_irq(ts->client->irq);
	}
}

static void axs15260_unregister_cb(void *data)
{
	bf61_tddi_register_ts_cb(NULL, NULL, NULL);
}

static int axs15260_probe(struct i2c_client *client)
{
	struct axs15260_ts *ts;
	struct input_dev *input_dev;
	int ret;

	ts = devm_kzalloc(&client->dev, sizeof(*ts), GFP_KERNEL);
	if (!ts)
		return -ENOMEM;

	ts->client = client;
	mutex_init(&ts->lock);

	/* Keep TDDI power rail enabled; never toggle shared reset LOW (LK loaded FW) */
	ts->vdd = devm_regulator_get_optional(&client->dev, "vdd");
	if (!IS_ERR(ts->vdd)) {
		ret = regulator_enable(ts->vdd);
		if (ret)
			dev_warn(&client->dev, "vdd enable failed: %d\n", ret);
	}

	input_dev = devm_input_allocate_device(&client->dev);
	if (!input_dev)
		return -ENOMEM;

	input_dev->name = "axs15260_ts";
	input_dev->id.bustype = BUS_I2C;
	input_dev->dev.parent = &client->dev;

	input_set_capability(input_dev, EV_KEY, BTN_TOUCH);
	input_set_abs_params(input_dev, ABS_MT_POSITION_X, 0, AXS_MAX_X, 0, 0);
	input_set_abs_params(input_dev, ABS_MT_POSITION_Y, 0, AXS_MAX_Y, 0, 0);
	input_set_abs_params(input_dev, ABS_MT_TOUCH_MAJOR, 0, 255, 0, 0);
	input_set_abs_params(input_dev, ABS_MT_PRESSURE, 0, 255, 0, 0);

	ret = input_mt_init_slots(input_dev, AXS_MAX_POINTS, INPUT_MT_DIRECT);
	if (ret)
		return ret;

	ret = input_register_device(input_dev);
	if (ret)
		return ret;

	ts->input_dev = input_dev;
	i2c_set_clientdata(client, ts);

	if (client->irq <= 0) {
		dev_err(&client->dev, "missing IRQ in DT\n");
		return -EINVAL;
	}

	ret = devm_request_threaded_irq(&client->dev, client->irq, NULL,
					axs15260_irq_handler,
					IRQF_TRIGGER_FALLING | IRQF_ONESHOT,
					"axs15260_ts", ts);
	if (ret) {
		dev_err(&client->dev, "request_threaded_irq(%d) failed: %d\n",
			client->irq, ret);
		return ret;
	}

	/* Clear any latched TP_INT left over from bootloader/panel init */
	{
		u8 drain[AXS_BUF_LEN];
		msleep(20);
		axs15260_read_bytes(ts, drain, sizeof(drain));
	}

	bf61_tddi_register_ts_cb(axs15260_pre_reset, axs15260_post_reset, ts);
	ret = devm_add_action_or_reset(&client->dev, axs15260_unregister_cb, ts);
	if (ret)
		return ret;

	dev_info(&client->dev, "AXS15260 touchscreen ready (addr=0x%02x, irq=%d)\n",
		 client->addr, client->irq);
	return 0;
}

static const struct i2c_device_id axs15260_id[] = {
	{ "axs15260", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, axs15260_id);

static const struct of_device_id axs15260_of_match[] = {
	{ .compatible = "axsemi,axs15260" },
	{ }
};
MODULE_DEVICE_TABLE(of, axs15260_of_match);

static struct i2c_driver axs15260_driver = {
	.driver = {
		.name = "axs15260_ts",
		.of_match_table = axs15260_of_match,
	},
	.probe = axs15260_probe,
	.id_table = axs15260_id,
};
module_i2c_driver(axs15260_driver);

MODULE_DESCRIPTION("AXS15260 I2C Touchscreen Driver for Famue BF61");
MODULE_LICENSE("GPL");

// SPDX-License-Identifier: GPL-2.0
/*
 * Famue BF61 480x800 2-lane MIPI-DSI Video Mode Panel Driver (AXS15260 / ST7701S)
 *
 * Timings & TDDI reset/suspend/resume verified bit-for-bit against BF61 factory LK
 * (st7701s_boe @ 0x48028640 / 0x480286c0):
 *   480x800 @ 60 Hz, 2-lane RGB888, SYNC_EVENT_VDO_MODE
 *   HFP=70, HSA=10, HBP=70 (htotal=630), VFP=125, VSA=2, VBP=20 (vtotal=947)
 *   TP_RST = GPIO174, LCM_RST = GPIO45 (active-low reset pulses, active-high GPIO)
 *   Resume:  TP_RST=1(10ms) -> LCM_RST=1(10ms) -> TP_RST=0(10ms) -> LCM_RST=0(20ms)
 *            -> TP_RST=1(10ms) -> LCM_RST=1(120ms) -> DCS 0x11(120ms) -> DCS 0x29(50ms)
 *   Suspend: DCS 0x28(100ms) -> DCS 0x10(50ms)
 */
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <video/mipi_display.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>


static DEFINE_MUTEX(bf61_tddi_cb_lock);
static void (*bf61_ts_pre_reset)(void *data);
static void (*bf61_ts_post_reset)(void *data);
static void *bf61_ts_cb_data;

void bf61_tddi_register_ts_cb(void (*pre_reset)(void *),
			      void (*post_reset)(void *),
			      void *data)
{
	mutex_lock(&bf61_tddi_cb_lock);
	bf61_ts_pre_reset = pre_reset;
	bf61_ts_post_reset = post_reset;
	bf61_ts_cb_data = data;
	mutex_unlock(&bf61_tddi_cb_lock);
}
EXPORT_SYMBOL_GPL(bf61_tddi_register_ts_cb);

struct bf61_panel {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct regulator *vio28;
	struct regulator *vldo28;
	struct gpio_desc *lcm_rst;
	struct gpio_desc *tp_rst;
	bool prepared;
};

static inline struct bf61_panel *to_bf61_panel(struct drm_panel *panel)
{
	return container_of(panel, struct bf61_panel, panel);
}

static const struct drm_display_mode bf61_axs15260_mode = {
	.clock       = 36700,
	.hdisplay    = 480,
	.hsync_start = 480 + 70,
	.hsync_end   = 480 + 70 + 10,
	.htotal      = 480 + 70 + 10 + 70,
	.vdisplay    = 800,
	.vsync_start = 800 + 125,
	.vsync_end   = 800 + 125 + 2,
	.vtotal      = 800 + 125 + 2 + 20,
	.width_mm    = 52,
	.height_mm   = 86,
};

static int bf61_panel_prepare(struct drm_panel *panel)
{
	struct bf61_panel *ctx = to_bf61_panel(panel);
	struct mipi_dsi_device *dsi = ctx->dsi;
	int ret;

	if (ctx->prepared)
		return 0;

	/* Silence AXS15260 touch IRQ during shared TDDI reset + flash reload */
	mutex_lock(&bf61_tddi_cb_lock);
	if (bf61_ts_pre_reset)
		bf61_ts_pre_reset(bf61_ts_cb_data);
	mutex_unlock(&bf61_tddi_cb_lock);

	/* Exact BF61 factory TDDI reset sequence (TP_RST=GPIO174, LCM_RST=GPIO45) */
	if (ctx->tp_rst && ctx->lcm_rst) {
		gpiod_set_value_cansleep(ctx->tp_rst, 1);
		msleep(10);
		gpiod_set_value_cansleep(ctx->lcm_rst, 1);
		msleep(10);
		gpiod_set_value_cansleep(ctx->tp_rst, 0);
		msleep(10);
		gpiod_set_value_cansleep(ctx->lcm_rst, 0);
		msleep(20);
		gpiod_set_value_cansleep(ctx->tp_rst, 1);
		msleep(10);
		gpiod_set_value_cansleep(ctx->lcm_rst, 1);
		msleep(120);
	}

	ret = mipi_dsi_dcs_exit_sleep_mode(dsi);
	if (ret < 0)
		dev_warn(&dsi->dev, "DCS exit_sleep_mode returned %d\n", ret);
	msleep(120);

	ret = mipi_dsi_dcs_set_display_on(dsi);
	if (ret < 0)
		dev_warn(&dsi->dev, "DCS set_display_on returned %d\n", ret);
	msleep(50);

	ctx->prepared = true;

	/* Allow AXS15260 touch firmware to settle, then clear latched INT & re-arm IRQ */
	mutex_lock(&bf61_tddi_cb_lock);
	if (bf61_ts_post_reset)
		bf61_ts_post_reset(bf61_ts_cb_data);
	mutex_unlock(&bf61_tddi_cb_lock);

	return 0;
}

static int bf61_panel_unprepare(struct drm_panel *panel)
{
	struct bf61_panel *ctx = to_bf61_panel(panel);
	struct mipi_dsi_device *dsi = ctx->dsi;

	if (!ctx->prepared)
		return 0;

	/* Exact BF61 factory suspend table: DCS 0x28(100ms) -> DCS 0x10(50ms) */
	mipi_dsi_dcs_set_display_off(dsi);
	msleep(100);
	mipi_dsi_dcs_enter_sleep_mode(dsi);
	msleep(50);

	ctx->prepared = false;
	return 0;
}

static int bf61_panel_get_modes(struct drm_panel *panel,
				struct drm_connector *connector)
{
	struct drm_display_mode *mode;

	mode = drm_mode_duplicate(connector->dev, &bf61_axs15260_mode);
	if (!mode)
		return -ENOMEM;

	drm_mode_set_name(mode);
	mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
	drm_mode_probed_add(connector, mode);

	connector->display_info.width_mm = bf61_axs15260_mode.width_mm;
	connector->display_info.height_mm = bf61_axs15260_mode.height_mm;
	return 1;
}

static const struct drm_panel_funcs bf61_panel_funcs = {
	.prepare   = bf61_panel_prepare,
	.unprepare = bf61_panel_unprepare,
	.get_modes = bf61_panel_get_modes,
};

static int bf61_panel_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct bf61_panel *ctx;
	int ret;

	ctx = devm_kzalloc(dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	ctx->dsi = dsi;
	mipi_dsi_set_drvdata(dsi, ctx);

	ctx->vio28 = devm_regulator_get_optional(dev, "vio28");
	if (IS_ERR(ctx->vio28))
		ctx->vio28 = NULL;
	ctx->vldo28 = devm_regulator_get_optional(dev, "vldo28");
	if (IS_ERR(ctx->vldo28))
		ctx->vldo28 = NULL;

	/* Request TDDI reset GPIOs initialized HIGH so probe never glitches panel */
	ctx->lcm_rst = devm_gpiod_get_optional(dev, "lcm-reset", GPIOD_OUT_HIGH);
	if (IS_ERR(ctx->lcm_rst))
		return dev_err_probe(dev, PTR_ERR(ctx->lcm_rst), "failed to get lcm-reset gpio\n");
	ctx->tp_rst = devm_gpiod_get_optional(dev, "tp-reset", GPIOD_OUT_HIGH);
	if (IS_ERR(ctx->tp_rst))
		return dev_err_probe(dev, PTR_ERR(ctx->tp_rst), "failed to get tp-reset gpio\n");

	dsi->lanes = 2;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO |
			  MIPI_DSI_MODE_VIDEO_HSE |
			  MIPI_DSI_MODE_LPM;

	drm_panel_init(&ctx->panel, dev, &bf61_panel_funcs,
		       DRM_MODE_CONNECTOR_DSI);

	ret = drm_panel_of_backlight(&ctx->panel);
	if (ret)
		return dev_err_probe(dev, ret, "failed to find backlight\n");

	drm_panel_add(&ctx->panel);

	ret = mipi_dsi_attach(dsi);
	if (ret < 0) {
		drm_panel_remove(&ctx->panel);
		return dev_err_probe(dev, ret, "mipi_dsi_attach failed\n");
	}

	dev_info(dev, "Famue BF61 AXS15260 480x800@60Hz TDDI panel attached (lcm_rst=%d tp_rst=%d)\n",
		 ctx->lcm_rst != NULL, ctx->tp_rst != NULL);
	return 0;
}

static void bf61_panel_remove(struct mipi_dsi_device *dsi)
{
	struct bf61_panel *ctx = mipi_dsi_get_drvdata(dsi);

	mipi_dsi_detach(dsi);
	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id bf61_panel_of_match[] = {
	{ .compatible = "famue,bf61-axs15260" },
	{ }
};
MODULE_DEVICE_TABLE(of, bf61_panel_of_match);

static struct mipi_dsi_driver bf61_panel_driver = {
	.probe  = bf61_panel_probe,
	.remove = bf61_panel_remove,
	.driver = {
		.name = "panel-famue-axs15260",
		.of_match_table = bf61_panel_of_match,
	},
};
module_mipi_dsi_driver(bf61_panel_driver);

MODULE_DESCRIPTION("Famue BF61 AXS15260 480x800 MIPI-DSI TDDI panel driver");
MODULE_LICENSE("GPL");

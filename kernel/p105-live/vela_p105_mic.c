// SPDX-License-Identifier: GPL-2.0-only
/* P105AP on Cascadia Linux 6.12. Build with prepare.py against the matching
 * kernel. The capture path and board connections follow Cascadia PR 100.
 * The installed MCA speaker and SPI1 touch drivers stay bound throughout.
 */
#include "audio.inc"
#include "codec.inc"

static bool activate;
module_param(activate, bool, 0444);
MODULE_PARM_DESC(activate, "Apply wiring and register capture (default check only)");

static struct of_changeset wiring;
static struct of_changeset attributes;
enum { SPI_GATE, RX_GATE, PINS, RX, SPI_BUS, CODEC, NNODES };
static struct device_node *part[NNODES];
static const u32 base = 0x56105000;
static const char * const names[] = {
	"spi2-ps@f1010ec", "i2s0-ps@f1010a0", "i2s0-pins",
	"audio-controller@4190000", "spi@2200000", "codec@0"
};

#define CHECK(op) do { int rc = (op); if (rc) return rc; } while (0)
#define NUM(key, ...) do { \
	const u32 values[] = { __VA_ARGS__ }; \
	CHECK(of_changeset_add_prop_u32_array(&attributes, n, key, values, ARRAY_SIZE(values))); \
} while (0)
#define STR(key, ...) do { \
	const char * const values[] = { __VA_ARGS__ }; \
	CHECK(of_changeset_add_prop_string_array(&attributes, n, key, values, ARRAY_SIZE(values))); \
} while (0)

static int add_part(int id, struct device_node *parent, u32 refclk, u32 gpio)
{
	struct device_node *n;
	char tag[48];

	/* Refuse both existing wiring and a phandle collision. */
	n = of_find_node_by_phandle(base + id);
	if (n) {
		of_node_put(n);
		return -EEXIST;
	}
	for_each_child_of_node(parent, n) {
		if (!strcmp(kbasename(n->full_name), names[id])) {
			of_node_put(n);
			return -EEXIST;
		}
	}
	part[id] = n = of_changeset_create_node(&wiring, parent, names[id]);
	if (!n)
		return -ENOMEM;
	if (!activate)
		return 0;
	strscpy(tag, names[id], sizeof(tag));
	strreplace(tag, '@', '\0');
	STR("name", tag);
	NUM("phandle", base + id);
	switch (id) {
	case SPI_GATE:
	case RX_GATE:
		STR("compatible", "apple,s5l8940x-pmgr-clk-gate");
		NUM("#clock-cells", 0);
		NUM("reg", id == SPI_GATE ? 0xf1010ec : 0xf1010a0, 4);
		NUM("clocks", refclk);
		STR("clock-output-names", id == SPI_GATE ? "spi2_ps" : "i2s0_ps");
		break;
	case PINS:
		STR("pins", "gpio76", "gpio77", "gpio78", "gpio79", "gpio80");
		STR("function", "periph");
		break;
	case RX:
		STR("compatible", "apple,p105-i2s0-capture");
		NUM("reg", 0x4190000, 0x1000, 0x41a0000, 0x1000,
		    0xfa01000, 0x1000, 0x7000000, 0x2d000);
		STR("reg-names", "i2s", "acs", "switch", "cdma");
		NUM("clocks", base + RX_GATE);
		STR("clock-names", "i2s");
		NUM("#clock-cells", 0);
		NUM("#sound-dai-cells", 0);
		STR("pinctrl-names", "default");
		NUM("pinctrl-0", base + PINS);
		NUM("apple,capture-dma-channel", 0x1c, 0);
		NUM("apple,audio-codec", base + CODEC);
		break;
	case SPI_BUS:
		STR("compatible", "apple,s5l8940x-spi");
		NUM("reg", 0x2200000, 0x1000);
		NUM("interrupts", 30);
		NUM("clocks", base + SPI_GATE);
		NUM("apple,clkdiv", 256);
		NUM("#address-cells", 1);
		NUM("#size-cells", 0);
		break;
	case CODEC:
		STR("compatible", "cirrus,cs42l81");
		NUM("reg", 0);
		NUM("spi-max-frequency", 1000000);
		NUM("select-gpios", gpio, 107, 1);
		NUM("clocks", base + RX);
		STR("clock-names", "mclk");
		break;
	}
	return 0;
}

static void release_nodes(void)
{
	int i;

	of_changeset_destroy(&attributes);
	of_changeset_destroy(&wiring);
	for (i = NNODES - 1; i >= 0; --i)
		of_node_put(part[i]);
}

static int build_wiring(void)
{
	struct device_node *soc, *pins, *clk, *parent;
	int i, ret = -ENODEV;

	of_changeset_init(&wiring);
	of_changeset_init(&attributes);
	if (!of_machine_is_compatible("apple,p105ap"))
		return ret;
	soc = of_find_node_by_path("/soc@30000000");
	pins = of_find_node_by_path("/soc@30000000/gpio@fa00000");
	clk = of_find_node_by_path("/refclk24mhz");
	if (!soc || !pins || !clk || !pins->phandle || !clk->phandle ||
	    !of_node_check_flag(soc, OF_POPULATED_BUS))
		goto out;
	for (i = 0; i < NNODES; ++i) {
		parent = i == CODEC ? part[SPI_BUS] : i == PINS ? pins : soc;
		ret = add_part(i, parent, clk->phandle, pins->phandle);
		if (ret)
			break;
	}
	/* 6.12 reads name and phandle at attach time. Prepare all properties
	 * before attaching any node. Notifiers see the complete tree. */
	list_splice_init(&attributes.entries, &wiring.entries);
out:
	of_node_put(clk);
	of_node_put(pins);
	of_node_put(soc);
	return ret;
}

static void undo_wiring(void)
{
	/* The built-in PMGR driver uses of_clk_add_provider without a remove
	 * handler. Remove only providers belonging to our two clock nodes. */
	of_clk_del_provider(part[SPI_GATE]);
	of_clk_del_provider(part[RX_GATE]);
	if (of_changeset_revert(&wiring))
		pr_err("vela-mic: tree rollback incomplete\n");
}

static int __init vela_mic_init(void)
{
	int ret = build_wiring();

	if (ret)
		goto done;
	if (!activate) {
		pr_info("vela-mic: board preflight passed, hardware untouched\n");
		goto done;
	}
	ret = s5l_audio_init();
	if (ret)
		goto done;
	ret = spi_register_driver(&p105_driver);
	if (ret)
		goto drop_audio;
	ret = of_changeset_apply(&wiring);
	if (!ret) {
		pr_info("vela-mic: added P105 capture wiring\n");
		return 0;
	}
	if (!of_node_check_flag(part[SPI_GATE], OF_DETACHED))
		undo_wiring();
	spi_unregister_driver(&p105_driver);
drop_audio:
	platform_unregister_drivers(s5l_drivers, ARRAY_SIZE(s5l_drivers));
done:
	release_nodes();
	return ret;
}

static void __exit vela_mic_exit(void)
{
	if (!activate)
		return;
	platform_unregister_drivers(s5l_drivers, ARRAY_SIZE(s5l_drivers));
	spi_unregister_driver(&p105_driver);
	undo_wiring();
	release_nodes();
}

module_init(vela_mic_init);
module_exit(vela_mic_exit);
MODULE_DESCRIPTION("Vela P105AP I2S0 microphone with runtime board setup");
MODULE_LICENSE("GPL");

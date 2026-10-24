// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2011
 * Promwad Innovation Company <www.promwad.com>
 * Written-by: Viktar Palstsiuk <viktar.palstsiuk@promwad.com>
 */

#include <dm.h>
#include <env.h>
#include <fdt_support.h>
#include <init.h>
#include <iomux.h>
#include <miiphy.h>
#include <stdio.h>
#include <video.h>
#include <asm/global_data.h>
#include <asm/io.h>
#include <asm/mach-types.h>
#include <asm/arch/cpu.h>
#include <asm/arch/soc.h>
#include <asm/arch/mpp.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/mii.h>

DECLARE_GLOBAL_DATA_PTR;

#define GREEN_LED		BIT(7)
#define PEX0_RST		BIT(13)
#define RED_LED			BIT(17)
#define GPU_RESET		BIT(38 - 32)
#define USB_HS_IND		BIT(46 - 32)
#define RST_GE			BIT(47 - 32)
#define RST_USB			BIT(48 - 32)

#define WTPLUG_TC_OE_LOW	(~(GREEN_LED | PEX0_RST | RED_LED))
#define WTPLUG_TC_OE_HIGH	(~(GPU_RESET | RST_GE | RST_USB))
#define WTPLUG_TC_OE_VAL_LOW	(GREEN_LED | PEX0_RST)
#define WTPLUG_TC_OE_VAL_HIGH	RST_GE

#define PEX1_EN			BIT(4)

#define MV88E1121_PAGE		22
#define MV88E1121_MAC_CTRL2	21
#define MV88E1121_RGMII_DELAYS	(BIT(5) | BIT(4))

int board_early_init_f(void)
{
	struct kwcpu_registers *cpu =
		(struct kwcpu_registers *)KW_CPU_REG_BASE;
	static const u32 kwmpp_config[] = {
		MPP0_NF_IO2,
		MPP1_NF_IO3,
		MPP2_NF_IO4,
		MPP3_NF_IO5,
		MPP4_NF_IO6,
		MPP5_NF_IO7,
		MPP6_SYSRST_OUTn,
		MPP7_GPO,		/* green LED */
		MPP8_TW_SDA,
		MPP9_TW_SCK,
		MPP10_UART0_TXD,
		MPP11_UART0_RXD,
		MPP12_GPO,
		MPP13_GPIO,		/* PEX0_RST: PERST# of mini PCIe on PCIe1 */
		MPP14_GPIO,		/* WLAN_DIS */
		MPP15_GPIO,
		MPP16_GPIO,
		MPP17_GPIO,		/* red LED */
		MPP18_NF_IO0,
		MPP19_NF_IO1,
		MPP20_GE1_0,
		MPP21_GE1_1,
		MPP22_GE1_2,
		MPP23_GE1_3,
		MPP24_GE1_4,
		MPP25_GE1_5,
		MPP26_GE1_6,
		MPP27_GE1_7,
		MPP28_GPIO,		/* power button */
		MPP29_GPIO,		/* WLAN LED */
		MPP30_GE1_10,
		MPP31_GE1_11,
		MPP32_GE1_12,
		MPP33_GE1_13,
		MPP34_GPIO,
		MPP35_GPIO,		/* PEX0_CLKREQ */
		MPP36_TW1_SDA,
		MPP37_TW1_SCK,
		MPP38_GPIO,		/* GPU_RESET */
		MPP39_AUDIO_I2SBCLK,
		MPP40_AUDIO_I2SDO,
		MPP41_AUDIO_I2SLRC,
		MPP42_AUDIO_I2SMCLK,
		MPP43_AUDIO_I2SDI,
		MPP44_GPIO,		/* WAKE_WIFI */
		MPP45_GPIO,		/* USB_IND */
		MPP46_GPIO,		/* USB2517 HS_IND/CFG_SEL1 strap */
		MPP47_GPIO,		/* RST_GE */
		MPP48_GPIO,		/* RST_USB */
		MPP49_GPIO,
		0
	};

	mvebu_config_gpio(WTPLUG_TC_OE_VAL_LOW, WTPLUG_TC_OE_VAL_HIGH,
			  WTPLUG_TC_OE_LOW, WTPLUG_TC_OE_HIGH);
	kirkwood_mpp_conf(kwmpp_config, NULL);

	/* Neither arch code nor Linux enables PCIe port 1 */
	setbits_le32(&cpu->ctrl_stat, PEX1_EN);

	return 0;
}

int board_init(void)
{
	struct kwgpio_registers *gpio1 =
		(struct kwgpio_registers *)MVEBU_GPIO1_BASE;

	gd->bd->bi_arch_number = MACH_TYPE_WTPLUG;
	gd->bd->bi_boot_params = mvebu_sdram_bar(0) + 0x100;

	/* Stock keeps GPU in reset 200 ms before PCIe init */
	mdelay(200);
	setbits_le32(&gpio1->dout, GPU_RESET);

	return 0;
}

/* Stock U-Boot enables RGMII delays in both ports of the 88E1121R */
static void wtplug_tc_phy_init(void)
{
	struct udevice *eth;
	struct mii_dev *bus;
	int addr, reg;

	if (uclass_first_device_err(UCLASS_ETH, &eth))
		return;

	bus = miiphy_get_dev_by_name(eth->name);
	if (!bus)
		return;

	for (addr = 0; addr < 2; addr++) {
		bus->write(bus, addr, MDIO_DEVAD_NONE, MV88E1121_PAGE, 2);
		reg = bus->read(bus, addr, MDIO_DEVAD_NONE, MV88E1121_MAC_CTRL2);
		bus->write(bus, addr, MDIO_DEVAD_NONE, MV88E1121_MAC_CTRL2,
			   reg | MV88E1121_RGMII_DELAYS);
		bus->write(bus, addr, MDIO_DEVAD_NONE, MV88E1121_PAGE, 0);
		reg = bus->read(bus, addr, MDIO_DEVAD_NONE, MII_BMCR);
		bus->write(bus, addr, MDIO_DEVAD_NONE, MII_BMCR,
			   reg | BMCR_RESET);
	}
}

/*
 * USB2517 latches CFG_SEL1 from its HS_IND pin at reset release. Board
 * pull there is wrong, so drive the level that selects SMBus configuration
 * while driver resets the hub, then hand the pin back to it.
 */
static void wtplug_tc_usb_hub_init(void)
{
	struct kwgpio_registers *gpio1 =
		(struct kwgpio_registers *)MVEBU_GPIO1_BASE;
	struct udevice *hub;
	int ret;

	clrbits_le32(&gpio1->dout, USB_HS_IND);
	clrbits_le32(&gpio1->oe, USB_HS_IND);

	ret = uclass_get_device_by_name(UCLASS_MISC, "usb-hub@2c", &hub);

	setbits_le32(&gpio1->oe, USB_HS_IND);

	if (ret)
		printf("USB hub: configuration failed (%d)\n", ret);
}

static void wtplug_tc_attach_console(const int file, const char *name)
{
	const char *devs = env_get(name);

	if (devs)
		iomux_doenv(file, devs);
}

static void wtplug_tc_video_init(void)
{
	struct video_priv *priv;
	struct udevice *video;
	int ret;

	ret = uclass_first_device_err(UCLASS_VIDEO, &video);
	if (ret) {
		printf("Video: init failed (%d)\n", ret);
		return;
	}

	/* The PCI video console appears only now, after console_init_r() */
	if (IS_ENABLED(CONFIG_CONSOLE_MUX)) {
		wtplug_tc_attach_console(stdout, "stdout");
		wtplug_tc_attach_console(stderr, "stderr");
	}

	priv = dev_get_uclass_priv(video);
	printf("Video: %dx%dx%d\n", priv->xsize, priv->ysize,
	       VNBITS(priv->bpix));
}

int board_late_init(void)
{
	wtplug_tc_phy_init();
	wtplug_tc_usb_hub_init();

	/* PCI needs the MBus windows and DRAM info set up by arch_misc_init() */
	pci_init();
	wtplug_tc_video_init();

	return 0;
}

/*
 * Give the kernel the board DTS without kirkwood-wtplug-tc-u-boot.dtsi:
 * Linux maps MBus windows for both PCIe ports itself.
 */
int ft_board_setup(void *blob, struct bd_info *bd)
{
	int node;

	node = fdt_path_offset(blob, "/mbus@f1000000/pcie@82000000/pcie@2,0");
	if (node < 0)
		return 0;

	return fdt_setprop_string(blob, node, "status", "okay");
}

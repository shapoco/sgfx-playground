// LcdTap (https://github.com/shapoco/lcdtap、MIT License) の sys_clock.cpp と
// hstx_out.cpp のクロック設定を元にしている

#include "clocks.hpp"

#include "hardware/clocks.h"
#include "hardware/pll.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/qmi.h"
#include "hardware/sync.h"
#include "hardware/vreg.h"
#include "pico/stdlib.h"

namespace {

// PLL_USB: 12 MHz x 104 = 1248 MHz、/ 2 = 624 MHz。480p の clk_sys (/ 2) と clk_usb (/ 13) の両方が作れる
constexpr uint32_t USB_VCO_HZ = 1248 * MHZ, USB_PLL_HZ = USB_VCO_HZ / 2;
// PLL_SYS、480p: 12 MHz x 84 = 1008 MHz、/ 4 / 2 = 126 MHz
constexpr uint32_t SD_VCO_HZ = 1008 * MHZ, SD_HSTX_HZ = SD_VCO_HZ / 8;
// PLL_SYS、720p: 12 MHz x 124 = 1488 MHz、/ 4 = 372 MHz。clk_sys にも使う
constexpr uint32_t HD_VCO_HZ = 1488 * MHZ, HD_HSTX_HZ = HD_VCO_HZ / 4;

// Flash のクロックは clk_sys / 3 (104 または 124 MHz)。RXDELAY 2、COOLDOWN 1、PAGEBREAK 2、MIN_DESELECT 7
constexpr uint32_t FLASH_TIMING = 0x60007203;

// 変えた QMI の設定は、次に Flash を読んだときから効く (キャッシュを通さずに読む)
void __force_inline touchFlash() { (void)*(volatile uint32_t *)XIP_NOCACHE_NOALLOC_BASE; }

// 割り込みを止めて RAM から実行し、設定を変えている間に Flash のコードを読まないようにする
void __no_inline_not_in_flash_func(switchClocks)(bool hd) {
  const uint32_t irq = save_and_disable_interrupts();

  // クロックを上げる前に Flash を遅くしておく
  hw_write_masked(&qmi_hw->m[0].timing, 6 << QMI_M0_TIMING_CLKDIV_LSB, QMI_M0_TIMING_CLKDIV_BITS);
  touchFlash();

  // PLL を触る前に、clk_sys と clk_ref を水晶に移す
  hw_clear_bits(&clocks_hw->clk[clk_sys].ctrl, CLOCKS_CLK_SYS_CTRL_SRC_BITS);
  while (clocks_hw->clk[clk_sys].selected != 0x1) tight_loop_contents();
  hw_write_masked(&clocks_hw->clk[clk_ref].ctrl, CLOCKS_CLK_REF_CTRL_SRC_VALUE_XOSC_CLKSRC,
                  CLOCKS_CLK_REF_CTRL_SRC_BITS);
  while (clocks_hw->clk[clk_ref].selected != 0x4) tight_loop_contents();
  clock_stop(clk_usb);
  clock_stop(clk_adc);
  clock_stop(clk_peri);
  clock_stop(clk_hstx);

  pll_init(pll_usb, 1, USB_VCO_HZ, 2, 1);
  const uint32_t hstxHz = hd ? HD_HSTX_HZ : SD_HSTX_HZ;
  pll_init(pll_sys, 1, hd ? HD_VCO_HZ : SD_VCO_HZ, 4, hd ? 1 : 2);
  clock_configure(clk_sys, CLOCKS_CLK_SYS_CTRL_SRC_VALUE_CLKSRC_CLK_SYS_AUX,
                  hd ? CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS : CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB,
                  hd ? HD_HSTX_HZ : USB_PLL_HZ, hd ? HD_HSTX_HZ : USB_PLL_HZ / 2);
  clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, USB_PLL_HZ, USB_PLL_HZ / 4);
  clock_configure(clk_usb, 0, CLOCKS_CLK_USB_CTRL_AUXSRC_VALUE_CLKSRC_PLL_USB, USB_PLL_HZ, 48 * MHZ);
  clock_configure(clk_hstx, 0, CLOCKS_CLK_HSTX_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, hstxHz, hstxHz);

  // Flash が選択されていない間に、速い設定へ
  while (!(ioqspi_hw->io[1].status & IO_QSPI_GPIO_QSPI_SS_STATUS_OUTTOPAD_BITS)) tight_loop_contents();
  qmi_hw->m[0].timing = FLASH_TIMING;
  touchFlash();

  restore_interrupts(irq);
}

}  // namespace

void initClocks(bool hd) {
  vreg_set_voltage(hd ? VREG_VOLTAGE_1_30 : VREG_VOLTAGE_1_25);
  sleep_ms(10);
  switchClocks(hd);
}

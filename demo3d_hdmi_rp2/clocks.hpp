#ifndef CLOCKS_HPP
#define CLOCKS_HPP

// クロックの設定。他の周辺の初期化より前に、core0 から 1 回だけ呼ぶ
//             640x480@60Hz        1280x720@60Hz
//   clk_hstx  126 MHz (PLL_SYS)   372 MHz (PLL_SYS)   ビットクロックの半分
//   clk_sys   312 MHz (PLL_USB)   372 MHz (PLL_SYS)
//   コア電圧  1.25 V              1.30 V
void initClocks(bool hd);  // hd: 1280x720

#endif

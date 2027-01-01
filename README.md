# ShapoGFX Playground

[ShapoGFX](https://github.com/shapoco/shapo-gfx/) を試すためのプレイグラウンドです。
継続的な保守は保証されません。

|作品|説明|
|:---:|:---|
|<a href="slit_scan_waltz"><img src="thumbnails/slit_scan_waltz.jpg" width="200" alt="Slit-Scan Waltz"></a>|**[Slit-Scan Waltz](slit_scan_waltz)**<br>ワルツを踊る 2 体の木の人形を、画面の行ごとに違う時刻で描くスリットスキャン。体がねじれ、二重らせんに編み上がる。過去のフレームは保存していない<br>**動作デバイス:** CoreS3/P4X、CYD (ESP32)、RP2350-Touch-LCD-2|
|<a href="kagami_mochi"><img src="thumbnails/kagami_mochi.jpg" width="200" alt="Kagami Mochi"></a>|**[Kagami Mochi](kagami_mochi)**<br>本体を鏡餅の部品が入った箱に見立て、傾けたり振ったりして積み上げるお正月のゲーム。正しい順に積むと新年を祝う画面になる。効果音付き。[スマホや PC のブラウザでも遊べる](https://shapoco.github.io/sgfx-playground/kagami_mochi/)<br>**動作デバイス:** CoreP4X、Web ブラウザ|
|<a href="pocket_tank"><img src="thumbnails/pocket_tank.jpg" width="200" alt="Pocket Tank"></a>|**[Pocket Tank](pocket_tank)**<br>本体を小さな水槽に見立て、傾けると透明な水とゴムのアヒルが実寸・実時間で揺れる流体シミュレーション。水は屈折と全反射だけで見える<br>**動作デバイス:** CoreP4X、RP2350-Touch-LCD-2|
|<a href="vigil"><img src="thumbnails/vigil.jpg" width="200" alt="VIGIL"></a>|**[VIGIL](vigil)**<br>朽ちた聖堂で、一人の騎士が黒い異形の群れと戦い続ける、3D アクションゲーム風のオートデモ。タップで視点を切り替えられる。効果音付き<br>**動作デバイス:** CoreS3/P4X、CYD (ESP32)、RP2350-Touch-LCD-2|
|<a href="quantization"><img src="thumbnails/quantization.jpg" width="200" alt="Quantization"></a>|**[Quantization](quantization)**<br>サーバールームで生まれた異質な立方体が、画面、人、街、地球を順に量子化していく物語デモ。BGM 付き<br>**動作デバイス:** CoreS3/P4X、CYD (ESP32)、RP2350-Touch-LCD-2|
|<a href="vessel"><img src="thumbnails/vessel.jpg" width="200" alt="VESSEL"></a>|**[VESSEL](vessel)**<br>体のないものが、鉄、水銀、神経、皮膚と器を乗り換えていく、2010 年ごろのデモシーン風の映像作品<br>**動作デバイス:** CoreS3/P4X、CYD (ESP32)、RP2350-Touch-LCD-2|
|<a href="demo3d_hdmi_rp2"><img src="thumbnails/demo3d_hdmi_rp2.jpg" width="200" alt="demo3d for RP2350 DVI-D Output"></a>|**[demo3d for RP2350 DVI-D Output](demo3d_hdmi_rp2)**<br>ShapoGFX の 3D デモを、RP2350 の HSTX から DVI-D (640x480 または 1280x720) で出力する<br>**動作デバイス:** Raspberry Pi Pico 2|
|<a href="demo3d_tamapara"><img src="thumbnails/demo3d_tamapara.jpg" width="200" alt="demo3d for Tamagotchi Paradise"></a>|**[demo3d for Tamagotchi Paradise](demo3d_tamapara)**<br>ShapoGFX の 3D デモを、FPU のない Cortex-M3 と 128x128 の画面で動かす試作。純正ファームウェアは残したまま起動できる<br>**動作デバイス:** たまごっちパラダイス|
|<a href="midnight_carousel"><img src="thumbnails/midnight_carousel.jpg" width="200" alt="Midnight Carousel"></a>|**[Midnight Carousel](midnight_carousel)**<br>凍った湖に立つ夜のメリーゴーラウンドから馬たちが駆け出し、オーロラの空へ舞い上がる、93 秒のショー<br>**動作デバイス:** CoreP4X|
|<a href="virtual_snow_globe"><img src="thumbnails/virtual_snow_globe.jpg" width="200" alt="Virtual Snow Globe"></a>|**[Virtual Snow Globe](virtual_snow_globe)**<br>本体を傾けると、画面の奥に本当にあるかのように見え方が変わる、クリスマス・イブの雪のジオラマ<br>**動作デバイス:** CoreP4X|
|<a href="weather_station"><img src="thumbnails/weather_station.jpg" width="200" alt="Weather Station"></a>|**[Weather Station](weather_station)**<br>天気と時刻に合わせて変わる 3D の草原を背景に、福岡市の現況と予報を表示するお天気モニター<br>**動作デバイス:** CoreP4X|

## ライセンス

以下を除き、[MIT License](LICENSE) です。

|対象|ライセンス|
|:---|:---|
|[demo3d_tamapara](demo3d_tamapara) 全体|GPL-3.0-or-later ([LICENSE](demo3d_tamapara/LICENSE)、[NOTICE](demo3d_tamapara/hw/NOTICE.md))|
|[demo3d_hdmi_rp2/dvi_out.cpp](demo3d_hdmi_rp2/dvi_out.cpp) のうち pico-examples に由来する部分|BSD-3-Clause ([ライセンス文](demo3d_hdmi_rp2/pico-examples-LICENSE.txt))|
|Cinzel: [Cinzel.ttf](midnight_carousel/assets/fonts/Cinzel.ttf)、[fonts.hpp](midnight_carousel/app/model/fonts.hpp)|SIL OFL 1.1 ([ライセンス文](midnight_carousel/assets/fonts/Cinzel-OFL.txt))|
|Noto Sans CJK JP: [サブセット](weather_station/assets/NotoSansCJKjp-Bold-subset.ttf)、[font_jp.hpp](weather_station/app/model/font_jp.hpp)|SIL OFL 1.1 ([ライセンス文](weather_station/assets/NotoSansCJKjp-OFL.txt))|
|DejaVu Serif Condensed: quantization の [serif_font.hpp](quantization/app/serif_font.hpp)、[title_font.hpp](quantization/app/title_font.hpp)|DejaVu Fonts License ([ライセンス文](quantization/DejaVu-LICENSE.txt))|
|DejaVu Serif Condensed: vigil の [label_font.hpp](vigil/app/model/label_font.hpp)|DejaVu Fonts License ([ライセンス文](vigil/DejaVu-LICENSE.txt))|

Weather Station が表示する天気データは [Open-Meteo](https://open-meteo.com/) (CC BY 4.0) のもので、無料の API は非商用に限られます。

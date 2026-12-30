# クリスマス・イブのバーチャルヴィネット（M5Stack CoreP4X）

CoreP4Xの画面を上から覗き込むと、画面の中に雪のジオラマが飛び出して
見えるアプリです。煙突のあるレンガ造りの家（屋根には雪、窓からは暖かい
明かり）、雪だるまと赤いスコップ、イルミネーションのともる
クリスマスツリーが、雪の地面の上に建っています。窓の手前を落ちる雪は
明かりに照らされて暖色に光り、家の前の地面も窓明かりに柔らかく
照らされます。

本体を持って傾けると、IMUで姿勢を推定し、ジオラマがその場に実在する
かのように見えるよう投影を変形します。タップで現在の姿勢を基準姿勢に
リセット、長押しでデバッグ表示（IMU値・視点・三角形数）の切り替えです。

## 動画

[![](./video_thumb.png)](https://x.com/shapoco/status/2135329258944045285)

## 座標系と配置

- 画面幅をジオラマ座標系で **10 m** とします（画面平面は z = 0、
  x, y ∈ [-5, 5] m。x は右、y は画面上方向、z は画面から手前）。
- ジオラマの地面は画面の奥へ **1.5 m** 沈んだ z = -1.5 m にあります。
- 地面は ±11 m まで広がり、斜めから覗いたときも画面の外側へ続いて
  見えます。画面矩形（|x|, |y| > 5 m）の外側は、遠くなるにつれて
  暗くなるよう頂点色に焼き込んであります。
- 屋根の棟（z ≈ +2.6 m）とツリーの星（z ≈ +3.4 m）は画面平面より
  手前に出るので、ジオラマが画面から飛び出して見えます。
- 基準姿勢（本体を水平に置き、画面を上、画面上端を奥に向けた姿勢）で、
  視点は画面中心から (0, -11, 12.6) m の位置にあるものとして投影します。

## IMUと投影の仕組み

姿勢推定と投影は [shapoco/xiamocon の imu_demo](https://github.com/shapoco/xiamocon/tree/main/cpp/example/imu_demo)
の考え方を踏襲しています（コードは流用せず、方式のみ実装）。

1. **相補フィルタ**: ジャイロを積分して姿勢クォータニオンを更新し、
   加速度から得た重力（鉛直上向き）方向へゆっくり補正します
   （時定数 0.7 秒）。静止時にはジャイロのバイアスも学習します。
   磁気センサがないためヨーは絶対推定できず、長時間で少しずれる
   ことがあります。タップで基準姿勢を再定義できます。
2. **視点の変換**: 視点は世界座標で固定し、姿勢の共役クォータニオンで
   画面ローカル座標へ変換します。
3. **オフアクシス投影**: 画面矩形を通してジオラマを見る投影
   （画面平面 z = 0 との交点に写す）を計算します。ShapoGFXには任意の
   投影行列を設定するAPIがないため、標準の透視投影の下で等価になる
   シアー変換をモデル行列に畳み込んでいます（導出は
   `app/christmas.cpp` の `buildScene()` のコメント参照）。

IMUはM5Unifiedの変換後座標（画面正面から見て +X 右、+Y 上、+Z 手前）
を使います。CoreP4XのBMI270版／LSM6DS3TR-C版のどちらでも同じ座標に
変換されます。起動ログにIMUの種類（`board: IMU BMI270` など）が出ます。

## 必要なもの

- M5Stack CoreP4X（ESP32-P4 rev v3.x で確認済みの構成）
- ESP-IDF **v5.5.4以降**（v5.5.7で開発。v5.5.4でもビルドできることを確認。5.5.1はESP32-P4 rev3非対応で起動しません）
- [ShapoGFX](https://github.com/shapoco/shapo-gfx) 1.27.0以降
  （環境変数 `SHAPOGFX_PATH` にクローンのパスを指定）
- M5GFX / M5Unified 0.3.1（`m5corep4x/components/board/idf_component.yml` で固定）
- モデル再生成時のみ: Blender、gltf2cppのPython依存
  （`pip install -r $SHAPOGFX_PATH/bin/requirements.txt`）

## ビルドと書き込み

```sh
export SHAPOGFX_PATH=/path/to/shapo-gfx
export IDF_PATH=/path/to/esp-idf          # 省略時は ~/esp/esp-idf
m5corep4x/build.sh                        # ファームウェアのビルド
m5corep4x/run.sh [PORT]                   # ビルドして書き込み
m5corep4x/monitor.sh [PORT]               # シリアルログ
```

ビルド済みバイナリは同梱していません。

## ホストプレビュー

実機なしでPC上でフレームをPNGに書き出せます。姿勢はシリアルコマンドと
同じ `pose` コマンドで与えます（pitch: 画面上端を手前へ倒すと正、
roll: 右端を下げると正、yaw: 正面から見て時計回りが正。単位は度）。

```sh
export SHAPOGFX_PATH=/path/to/shapo-gfx
./preview.sh -t 2.0 previews/front.png
./preview.sh -t 2.0 -x 'pose 0 25' previews/tilt-roll25.png
./preview.sh -t 1.0 -n 4 -i 0.45 -g 4 previews/snow-anim.png
```

## 操作とシリアルコマンド

- **傾ける**: ジオラマを覗き込む視点が変わります。
- **タップ**: 現在の姿勢を基準姿勢にリセットします
  （水平に置いてタップするのがおすすめです）。
- **長押し**: デバッグ表示（IMU値・視点・三角形数）の切り替え。

シリアルコンソール（USB Serial/JTAG）から:

| コマンド | 意味 |
|---|---|
| `pose PITCH ROLL [YAW]` | 姿勢を手動指定（プレビュー用） |
| `pose auto` | IMUによる姿勢推定に戻る |
| `reset` / `imureset` | 基準姿勢をリセット |
| `imuflip x\|y\|z` | IMU軸の符号を反転（実機で符号が逆だった場合の逃げ道） |
| `snow N` | 雪の粒の数（0〜260、既定200） |
| `lights on\|off\|blink` | ツリーのイルミネーション |
| `eye X Y Z` | 基準姿勢での視点位置（m） |
| `gain X` | 傾けに対する視点移動の倍率（0〜3、既定1） |
| `debug [on\|off]` | デバッグ表示 |
| `stats` | 三角形数・IMU値・視点を表示 |
| `help` | コマンド一覧 |

5秒ごとに `christmas: tris ...`（三角形数・ドロップ・スパン）と
`christmas: perf us/frame build ... | draw core0/core1 ...`、
IMU値と視点座標がログに出ます。`board: ... fps` と合わせて
実機性能の切り分けに使えます。

## ファイル構成

| パス | 内容 |
|---|---|
| `app/christmas.cpp` | アプリ本体（姿勢推定・投影・雪・イルミネーション） |
| `app/model/diorama_model.hpp` | gltf2cpp生成のジオラマモデル（手で編集しない） |
| `assets/make_diorama_blender.py` | Blenderでジオラマを生成するスクリプト |
| `make_models.sh` | モデル再生成（Blender → gltf2cpp）。途中の `diorama.blend`、`diorama.glb`、`textures/*.png` は `assets/out/` に出力（git管理外） |
| `m5corep4x/` | CoreP4X用のESP-IDFプロジェクト（`config.hpp`、`sdkconfig.defaults`、スクリプト） |
| `m5corep4x/components/board/` | CoreP4Xのボード層（パネル・タッチ・IMU・フレームループ） |
| `host/`、`preview.sh` | PCプレビュー |
| `previews/` | プレビュー画像（正面・傾け・雪アニメーション） |

モデルは素材ごとに結合した約6,400三角形（表示時は約2,800三角形）、
テクスチャは128〜256pxです。雪・イルミネーション・窓のグロー・煙は
動的なビルボードクワッド（最大約340枚）で描いています。

## 既知の制限

- ヨー（重力軸まわりの回転）は磁気センサがないため絶対推定できず、
  長時間で少しずれます。タップでリセットしてください。
- 視点位置は固定の仮定です。実際に目がその位置にないと、傾けたときの
  視差は近似になります（`eye` / `gain` コマンドで調整できます）。
- 大きく傾けると（30度以上）投影の歪みが目立ちます。

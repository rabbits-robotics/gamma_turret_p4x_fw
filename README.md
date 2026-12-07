# gamma_turret_p4x_fw

gamma_turret_p4x 基板（M5Stack CoreP4X / ESP32-P4 を載せるベース基板）のファームウェア。
いま入っているのは、CoreP4X の電源の初期化と、CoreP4X を単体で確かめる立ち上げ確認アプリ。モータの制御はまだ入っていない。

## システム構成

```
[ PC ]
  │ USB（USB-Serial-JTAG、コンソール）
  ▼
[ CoreP4X（ESP32-P4） ]
  ├── I2C → 電源 IC（M5PM1）、IO エキスパンダ（M5IOE1）、IMU（LSM6DS3TR-C）
  └── M5-Bus → 3.3V（IO エキスパンダで入れる）、G39
```

## I/O

| 対象 | ペリフェラル | 内容 |
|---|---|---|
| 電源 IC | I2C0、100 kHz | M5PM1。入力電圧の読み出し、電源ボタンの設定 |
| IO エキスパンダ | I2C0、400 kHz | M5IOE1。周辺回路の 3.3V（L3B）の入り切り。M5-Bus の 3.3V はここを通る |
| IMU | I2C0、400 kHz | LSM6DS3TR-C。立ち上げ確認アプリが 1 kHz で読む |
| PC | USB-Serial-JTAG | コンソール。側面の USB-C |
| G39 | GPIO | M5-Bus の 21 番。立ち上げ確認アプリが、起動の目印として High にする |

ピンと I2C アドレスは `src/board.hpp` が正。

### CAN ID 一覧

| 定数名 | TX ID | RX ID | 内容 |
|---|---|---|---|

## 共通仕様

| 項目 | 値 |
|---|---|
| システムクロック | 400 MHz（デュアルコア） |
| CAN ビットレート | - |
| 制御周期 | - |

## 依存ライブラリ

| ライブラリ | バージョン | 参照方法 |
|---|---|---|
| [M5PM1](https://github.com/m5stack/M5PM1) | 1.0.7 | git submodule |
| [M5IOE1](https://github.com/m5stack/M5IOE1) | 1.0.9 | git submodule |
| [espressif/i2c_bus](https://components.espressif.com/components/espressif/i2c_bus) | 固定していない（1.x） | ESP-IDF のコンポーネント管理がビルド時に取得する |

```bash
git submodule update --init
```

## 開発環境

VS Code + PlatformIO IDE 拡張機能。platform とボードの定義は `platformio.ini` と `boards/`、ESP-IDF の設定は `sdkconfig.defaults` が正（生成される `sdkconfig.*` は追跡しない）。

- platform は [pioarduino](https://github.com/pioarduino/platform-espressif32) を使う。公式の espressif32 は ESP32-P4 に対応していない
- pioarduino は、依存として pioarduino 版の PlatformIO Core を入れ、公式の Core を置き換える。platform と Core の版は対で使う
- framework は ESP-IDF
- Windows では VS Code か PowerShell からビルドする。Git Bash（MSYS）からだと、ツールのインストーラが非対応として止まる
- 初回のビルドは、`espressif/i2c_bus` を取得するのでネットワークが要る
- チップの版は `sdkconfig.defaults` で v3.0 以上向けにしている。v3 未満のチップでは動かない（v3 未満と v3 以上のバイナリには互換が無い）

## ビルド・書き込み

CoreP4X の側面の USB-C を PC につなぐ（USB-Serial-JTAG として見える）。

```bash
pio run                                        # ビルド
pio run --target upload --upload-port <ポート>   # 書き込み
pio device monitor --port <ポート>              # コンソール
```

### 立ち上げ確認アプリ

CoreP4X を単体で確かめるための別ビルド。USB コンソールから 1 行のコマンドで操作する。ビルドの出力先が分かれるので、通常ビルドには影響しない。

```bash
pio run -e bringup_test --target upload --upload-port <ポート>
```

起動のたびに、G39 を High にし、電源を初期化して、時刻と結果を本体のフラッシュ（NVS）に記録する。USB をつながずに 5V だけで起動した回も、あとから USB をつないで `b` で読める。記録は直近の 16 回ぶん。

| コマンド | 動き |
|---|---|
| `b` | 起動の記録を、新しい順に出す |
| `B` | 起動の記録と通し番号を消す |
| `s` | I2C のアドレス 0x08〜0x77 を走査して、応答したアドレスを出す |
| `p` | 電源の状態を出す。電源 IC の入力電圧、5V の入出力の電圧、バッテリー電圧、電源の種類、電源の設定。IO エキスパンダの方向と出力のレジスタ。チップの版 |
| `l <0\|1>` | L3B（M5-Bus の 3.3V）を切る / 入れる |
| `g <0\|1>` | G39 を Low / High にする |
| `d <0\|1>` | 電源ボタンの 2 回押しでの電源断を、有効 / 無効にする |
| `o <0\|1>` | 電源 IC の 5V の昇圧出力を切る / 入れる |
| `i <秒>` | IMU を 1 kHz で読み、終わったら集計を出す（1〜3600 秒）。途中でキーを押すと、そこまでの集計を出してやめる |
| `r <秒>` | IMU を 1 kHz で読んでメモリにため、終わってから生の値を CSV で出す（1〜10 秒） |
| `h` | コマンドの一覧 |

- `b` の行は `B,` で始まる。項目の並びは、最初に出る見出しの行のとおり。時刻の単位は µs。`ioe1_err` と `pm1_err` の `-100` は、手前の段が失敗して初期化を呼ばなかったことを表す
- `i` の行は `I,` で始まる。周期（平均、最小、最大）、周期が 1000 µs から 200 µs を超えて外れた回数、1500 µs を超えた回数、ジャイロと加速度の平均と標準偏差を出す。標準偏差は、1 kHz の生の値と、10 回ぶんを平均して 100 Hz にした値の 2 通り
- `r` の行は `R,` で始まる。時刻 [µs] のあとに、ジャイロ 3 軸と加速度 3 軸の生の値が続く。ジャイロは 0.070 dps、加速度は 0.000244 g を掛けると物理量になる

## 運用上の注意

- CoreP4X の電源ボタンは、1 回押しでリセット、2 回押しで電源断、長押しで書き込みモードになる
- 立ち上げ確認アプリの `d`、`o`、`l` で変えた設定は、電源 IC と IO エキスパンダの中にある。リセットや書き換えのあと、5V を切ったあとに残るかは、まだ確かめていない

## 設計方針

現在の方針と、その理由。

- 起動時に、自分のコードでは待ちを入れない。復電ですぐ動き出すため。公式ライブラリの中には短い待ちがある（電源 IC と IO エキスパンダの初期化でそれぞれ 10 ms、I2C の転送ごとに 0.5 ms）。電源 IC が応答しないときは、初期化が 0.8 秒待ってやり直す（3.3V を入れたあと）
- 電源の初期化は、途中で失敗しても止まらず、結果を残して先へ進む。電源 IC が応答しないだけで全体が止まらないようにするため
- 電源 IC と IO エキスパンダは、M5Stack の公式ライブラリで扱う。出荷時ファームウェアと同じもので、実機で動くことが分かっているため
- IMU は、ESP-IDF 標準の I2C ドライバで直接読む。1 kHz の読み出しに、ほかのライブラリを挟まないため
- 立ち上げ確認アプリは、通常のファームウェアから切り離す。通常のファームウェアが変わっても、同じ条件で確かめ直せるようにするため

## ライセンス

MIT。[LICENSE](./LICENSE) を参照。

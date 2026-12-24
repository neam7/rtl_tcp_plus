<p align="center">
<a href="../README.md">English</a> ·
<a href="README_ES.md">Español</a> ·
<a href="README_IT.md">Italiano</a> ·
<a href="README_FR.md">Français</a> ·
<a href="README_PT.md">Português</a> ·
<b>日本語</b> ·
<a href="README_ZH.md">中文</a>
</p>

# rtl_tcp_plus

RTL-SDR（HF 対応の RTL-SDR Blog V4 を含む）用のストリーミングサーバーです。SpyServer と同じように、生の IQ
全体ではなく、**帯域の狭い、すでにフィルタ済みの一部分**だけを送ります。目標は、Wi-Fi 越しでもなめらかに動き、
ドングルが受信できるすべての帯域に届くリモート受信機です。[DX Pocket](../../DXPocket) や他の SpyServer
クライアントで使えます。

ライセンス: BSD 3 条項（`LICENSE` を参照）。ゼロから書いたもので、他のプロジェクトのコードは使っていません。

## 目次

**[第 1 部 · Linux にインストールする](#p1)**
1. [必要なもの](#p1-1)
2. [RTL-SDR Blog のドライバーと `rtl_tcp` を入れる](#p1-2)
3. [`rtl_tcp_plus` をビルドしてインストールする](#p1-3)
4. [実行する](#p1-4)
5. [動かし続ける](#p1-5)
6. [DX Pocket をつなぐ](#p1-6)
7. [ネットワークと安全](#p1-7)
8. [困ったとき](#p1-8)

**[第 2 部 · 技術情報](#p2)**
1. [なぜ作ったか](#p2-1)
2. [設計](#p2-2)
3. [信号の流れ](#p2-3)
4. [ウィンドウと再同調](#p2-4)
5. [プロトコル](#p2-5)
6. [オプション](#p2-6)
7. [状態](#p2-7)
8. [測定結果](#p2-8)
9. [ビルドとテスト](#p2-9)

---

<a id="p1"></a>
# 第 1 部 · Linux にインストールする

手順は Debian、Ubuntu、Raspberry Pi OS（`apt`）向けです。Fedora と Arch のパッケージ名も載せています。
サーバーは、同じネットワーク内の別のマシンから実機の RTL-SDR Blog V4 で試しました（[状態](#p2-7)を参照）。
この部のコマンドは、各ドライバーの説明とこのプロジェクトの `Makefile` に従っています。このガイドのために
すべてを再実行したわけではないので、うまくいかないものがあれば教えてください。

<a id="p1-1"></a>
## 1.1 必要なもの

- Linux のパソコンまたはボード（Raspberry Pi のような ARM64 でも動くはずですが、CPU 使用率は**測っていません**）。
  スマートフォンと同じネットワークに置きます。
- RTL-SDR ドングル。**RTL-SDR Blog V4** で HF（28.8 MHz 未満）を使うには、ドライバーの Blog 版が必要です。
- C コンパイラ、`make`、`git`、`cmake`、`libusb` のヘッダー。

```
# Debian, Ubuntu, Raspberry Pi OS
sudo apt update
sudo apt install build-essential git cmake pkg-config libusb-1.0-0-dev

# Fedora
sudo dnf install gcc make git cmake pkgconf-pkg-config libusb1-devel

# Arch
sudo pacman -S base-devel git cmake libusb
```

<a id="p1-2"></a>
## 1.2 RTL-SDR Blog のドライバーと `rtl_tcp` を入れる

`rtl_tcp_plus` は USB ドングルと直接話しません。GPL の `librtlsdr` を含むローカルの `rtl_tcp` から読みます。
V4 のアップコンバーター（HF）を動かすため、**RTL-SDR Blog** のフォークを使ってください。

ディストリビューションの `rtl-sdr` を入れている場合は、Blog 版が隠れないように先に削除します。

```
sudo apt purge ^librtlsdr
sudo apt remove rtl-sdr
```

次に Blog 版ドライバーをビルドしてインストールします。

```
git clone https://github.com/rtlsdrblog/rtl-sdr-blog
cd rtl-sdr-blog
mkdir build && cd build
cmake ../ -DINSTALL_UDEV_RULES=ON
make
sudo make install
sudo cp ../rtl-sdr.rules /etc/udev/rules.d/
sudo ldconfig
```

カーネルがドングルをテレビ用として使わないようにし、ドングルを抜き差しします（または再起動します）。

```
echo 'blacklist dvb_usb_rtl28xxu' | sudo tee /etc/modprobe.d/blacklist-dvb_usb_rtl28xxu.conf
```

ドングルが動くか確認します。

```
rtl_test -t
```

<a id="p1-3"></a>
## 1.3 `rtl_tcp_plus` をビルドしてインストールする

```
git clone https://github.com/neam7/rtl_tcp_plus.git
cd rtl_tcp_plus
make                  # build/rtl_tcp_plus
make test             # フィルタとチューナーの単体テスト
sudo make install     # /usr/local/bin/rtl_tcp_plus   (PREFIX=... で変更)
```

必要なのは C コンパイラ、`libm`、pthreads だけです。

<a id="p1-4"></a>
## 1.4 実行する

2 つのプログラムを 2 つのターミナルで動かします（[監視スクリプト](#p1-5)に任せることもできます）。

```
rtl_tcp -a 127.0.0.1 -p 1234      # ドングル。このマシンからだけ届く
rtl_tcp_plus -p 5555              # SpyServer クライアントはここにつなぐ
```

`rtl_tcp_plus -h` でオプションが一覧できます（[オプション](#p2-6)）。ドングルはクライアントが受信している間だけ
開かれます。**同時に 1 台のクライアント**だけ受け付け、2 台目は 1 台目が切れるまで待ちます。

<a id="p1-5"></a>
## 1.5 動かし続ける

`contrib/rtl-tcp-monitor.sh` は `rtl_tcp`（ローカル専用）と `rtl_tcp_plus` をいっしょに起動し、どちらかが止まると
10 秒後に両方を再起動します。コピーして、先頭のパス（`RTL_TCP`、`RTL_TCP_PLUS`、そして作者のホームフォルダを
指している **`LOG`**）を書き換え、実行可能にします。

```
sudo install -m 755 contrib/rtl-tcp-monitor.sh /usr/local/bin/rtl-tcp-monitor.sh
```

起動時に自動で始めるには、`systemd` のユニットを使います（例です。ここでは試していません）。
`/etc/systemd/system/rtl-tcp-plus.service` として保存します。

```
[Unit]
Description=rtl_tcp と rtl_tcp_plus (DX Pocket 用)
After=network-online.target
Wants=network-online.target

[Service]
ExecStart=/usr/local/bin/rtl-tcp-monitor.sh
Restart=always

[Install]
WantedBy=multi-user.target
```

```
sudo systemctl daemon-reload
sudo systemctl enable --now rtl-tcp-plus
```

スクリプトには `bash` 4.3 以上が必要です（`wait -n`）。

<a id="p1-6"></a>
## 1.6 DX Pocket をつなぐ

DX Pocket で **Remote SDR** を開き、**Airspy** キー（SpyServer）を選んで、コンピューターのアドレスを入力します。
たとえば `spy://192.168.1.50:5555` または `192.168.1.50:5555` です。RTL-SDR キー（`rtl://`）は使わないでください。
それは、このサーバーを使わない単純な `rtl_tcp` 用です。

<a id="p1-7"></a>
## 1.7 ネットワークと安全

- `rtl_tcp_plus` はコンピューターの**すべての**インターフェースで待ち受け、**パスワードも暗号化もありません**。
  家庭内ネットワークか、WireGuard のような VPN で使ってください。**ルーターでポート 5555 を転送しないでください。**
- `rtl_tcp` は `127.0.0.1` のままにして、生のストリームが外に出ないようにします。
- ファイアウォールを使うなら、自分のネットワークにだけポートを開けます。たとえば `ufw` では次のとおりです。

```
sudo ufw allow from 192.168.1.0/24 to any port 5555 proto tcp
```

<a id="p1-8"></a>
## 1.8 困ったとき

| 症状 | 確認すること |
|---|---|
| `rtl_test` が `usb_claim_interface error -6` と言う、またはデバイスが見つからない | カーネルのドライバーがドングルを使っています。手順 1.2 の `blacklist` を行い、ドングルを抜き差しするか再起動してください。 |
| root でしか動かない | udev ルールがありません。`rtl-sdr.rules` を `/etc/udev/rules.d/` にコピーして、ドングルを挿し直してください。 |
| V4 で HF が聞こえない | Blog 版ではなくディストリビューションの `rtl_tcp` を使っています。`which rtl_tcp` で確認し、1.2 のとおり入れ直してください。 |
| DX Pocket がつながらない | 動いていますか。`ss -ltnp \| grep -E '1234\|5555'` で両方のポートが見えるはずです。同じネットワークですか。ファイアウォールは。 |
| 音が途切れる、ウォーターフォールが遅い | 既定の `-r 1024000` のままにします。Wi-Fi が弱いなら、コンピューターを近づけるか有線にします。 |
| 2 台目のスマートフォンがつながらない | 同時に 1 台だけです。1 台目が切れるまで待ってください。 |

---

<a id="p2"></a>
# 第 2 部 · 技術情報

<a id="p2-1"></a>
## 2.1 なぜ作ったか

`rtl_tcp` はドングルが作る全サンプルを送ります。240 kHz で 3.8 Mbit/s、広帯域 FM では 15 Mbit/s です。Wi-Fi が 1 秒
止まると、ストリームは遅れて届き、ウォーターフォールが這うように動きます。ドングルのそばでフィルタとデシメーション
をするサーバーなら、送る量が 5〜20 分の 1 になり、ハードウェアに触れずに、取り込んだ帯域の中（既定の速度で約
800 kHz）で再同調できます。

<a id="p2-2"></a>
## 2.2 設計

```
RTL-SDR --USB--> rtl_tcp (RTL-SDR Blog 版、無改造、GPL)
                   | localhost, 1.024 MS/s (-r), 8 ビット IQ
                   v
              rtl_tcp_plus (BSD-3)  --Wi-Fi-->  SpyServer クライアント
                 u8 -> float
                 ソフトウェアチューナー (NCO)    src/nco.c
                 ハーフバンド・デシメーター      src/decimator.c
```

`rtl_tcp` は意図的に別のプログラムのままです。GPL の `librtlsdr` を含んでおり、ソケット越しに話すことで、
このコードが自分のライセンスのままでいられます。V4 で HF が動くのは、Blog 版の `rtl_tcp` がアップコンバーターを
制御するからです。

| ファイル | 役割 |
|---|---|
| `src/main.c` | オプションと起動。 |
| `src/rtlsrc.c` | `rtl_tcp` 経由のドングル。接続、12 バイトのあいさつの読み取り、コマンド送信、IQ の読み取り。 |
| `src/nco.c` | ソフトウェアチューナー。取り込んだ帯域内の信号を 0 Hz に移します。位相が続くので、再同調でクリック音が出ません。 |
| `src/decimator.c` | 1〜8 段の 1/2 ハーフバンド段のカスケード。フィルタが状態を保つので、どんなブロックサイズでも同じストリームになります。 |
| `src/spyserver.c` | SpyServer プロトコル、ストリームのスレッド、クライアントへのキュー。 |

<a id="p2-3"></a>
## 2.3 信号の流れ

1. `rtl_tcp` から、16384 バイト（複素サンプル 8192 個）ずつ、符号なし 8 ビット IQ を読む。
2. float に変換する（おおよそ -1 〜 1）。
3. NCO と混合する。目的の信号が 0 Hz に来る。
4. クライアントの指定した回数だけ 1/2 にデシメーションする（最大 7 段）。
5. クライアントが設定したデジタルゲインをかけて、8 ビットまたは 16 ビットの IQ として送る。

送る IQ のレートは、ドングルのレートを段数ぶん右にシフトしたものです。1.024 MS/s なら 512、256、128 kS/s と続きます。

<a id="p2-4"></a>
## 2.4 ウィンドウと再同調

ドングルは固定のレート（指定がなければ 1.024 MS/s）で動き、クライアントがその中で動き回っても同じ場所のままです。
その移動がソフトウェアミキサーです。使えるウィンドウは、中心から両側にドングルのレートの 39 % で、ドングルは目的の信号から
そのレートの 1/8 ずらして同調します。こうして直流のスパイクが邪魔になりません。ドングルを再同調するのは、目的の
信号がウィンドウの端に近づいたときだけです。

`-r` でドングルのレートを決めます。2.048 MS/s にすると、チューナーが約 2 MHz を通すので、聞いている局の周りの
強い局が過負荷を起こします。強い局の隣にある弱い地元 FM 局で測りました（RTL-SDR Blog V4、各 3 回）。

| ドングルのレート | エンベロープの落ち込み | FM 信号の標準偏差 |
|---|---|---|
| 2.048 MS/s | 6.9〜7.1 % | 82 kHz（ほとんどがノイズ） |
| 1.024 MS/s | 2.3〜2.4 % | 39 kHz |

レートを下げる代わりに、ドングルを再同調するまでのウィンドウが 1.6 MHz ではなく約 800 kHz になります。
HF やアマチュア無線の帯域なら十分です。

<a id="p2-5"></a>
## 2.5 プロトコル

**ドングル側（`rtl_tcp`）:** コマンドは 1 バイトと、ビッグエンディアンの 32 ビット値です。

| バイト | コマンド |
|---|---|
| `0x01` | 周波数 |
| `0x02` | サンプリングレート |
| `0x03` | ゲインモード（1 = 手動） |
| `0x05` | 周波数補正（ppm） |
| `0x08` | AGC モード |
| `0x0d` | チューナーゲイン（インデックス指定） |
| `0x0e` | バイアスティー（定義のみ、未使用） |

**クライアント側（SpyServer）:** バージョン 2.0.1700（コードは `(2 << 24) | 1700` と書く）、リトルエンディアン。
クライアントが HELLO を送り、サーバーが DEVICE_INFO（デバイス種別 3、RTL-SDR）と CLIENT_SYNC で答えます。
クライアントが設定（IQ 形式、周波数、デシメーション、ゲイン、デジタルゲイン、ストリーミング開始）を送り、IQ
メッセージ（8 ビットは種別 100、16 ビットは 101）が返ります。PING には応答します。クライアントは同時に 1 台で、
ストリームにはキューがあります。追いつけないクライアントには、遅れが増え続ける代わりに最新のデータが渡されます
（捨てたブロック数は数えられ、クライアントが切れたときに記録されます）。

<a id="p2-6"></a>
## 2.6 オプション

| オプション | 意味 | 既定値 |
|---|---|---|
| `-p port` | SpyServer クライアントがつなぐポート | 5555 |
| `-H host` | ドングルを持つ `rtl_tcp` のホスト | 127.0.0.1 |
| `-P port` | そのポート | 1234 |
| `-g step` | チューナーゲインの固定ステップ。省略すると自動 | 自動 |
| `-r rate` | ドングルのサンプリングレート（225001〜2400000） | 1024000 |
| `-G steps` | チューナーのゲインステップ数 | 29（R820T、R828D） |
| `-c ppm` | 周波数補正。起動時に送る | 0 |
| `-f hz` | 開始時の周波数 | 98000000 |
| `-m hz`, `-M hz` | 同調できる最低周波数と最高周波数 | 500000 と 1766000000 |

<a id="p2-7"></a>
## 2.7 状態

| 項目 | 状態 |
|---|---|
| ハーフバンド・デシメーターのカスケード（1〜8 段の 1/2） | 完了、測定済み |
| ソフトウェアチューナー（NCO） | 完了 |
| localhost 経由で `rtl_tcp` を読む | 完了、偽の `rtl_tcp` で試験済み |
| SpyServer プロトコル: hello、デバイス情報、sync、ping、設定、8 / 16 ビット IQ | 完了、試験用クライアントと DX Pocket で試験済み |
| ゲインステップ（固定または自動）を `rtl_tcp` に転送 | 完了。rtl_tcp の `set tuner gain by index`（0x0d）を使い、Blog 版の `rtl_tcp` で動作を確認（40 m でステップ 0 から 28 までレベルが約 20 dB 上がる） |
| ppm（`-c`） | 起動時に転送 |
| バイアスティー、複数クライアント、ウォーターフォール用の広い FFT | 未実装 |
| 実機の RTL-SDR Blog V4、LAN 内の別のマシンから（2026-12-22） | 動作: FM、40 m、WWV 10 MHz（キャリアは +8 Hz）、20 m。256 kS/s で安定、途切れは最大 90 ms |
| ARM64 の Linux ボードでの動作と CPU 使用率 | 未測定 |

<a id="p2-8"></a>
## 2.8 測定結果

2.048 MS/s から 256 kS/s（3 段）の経路に通した試験信号:

| 項目 | 結果 |
|---|---|
| 通過帯域内のトーン（90 kHz） | 0.000 dB |
| 170 kHz から折り返すエイリアス | -84.5 dB |
| 600 kHz から折り返すエイリアス | -150 dB |
| 20 dB 強い隣接信号（同調後） | 目的信号より 65 dB 低い（除去 85 dB） |
| 任意のブロックサイズ | 出力は同一 |
| CPU、経路全体、2.048 MS/s 入力 | Apple silicon の 1 コアの約 1 %。**ARM ボードでは未測定** |

クライアントを接続したサーバー全体で、その Mac では 1 コアの約 1.5 % とメモリ 1.6 MB でした。
合成トーンでの測定で、アンテナの信号ではありません。

<a id="p2-9"></a>
## 2.9 ビルドとテスト

```
make                 # build/rtl_tcp_plus
sudo make install    # /usr/local/bin/rtl_tcp_plus (PREFIX=... で変更)
make test            # フィルタとチューナーの単体テスト
make bench           # 信号経路の CPU コスト
python3 tests/spy_test.py [ドングルのレート]   # 偽の rtl_tcp に対するチェーン全体の試験（python3 と numpy が必要）
```

`tests/fake_rtl_tcp.py` は、この試験で使う偽のドングルです。ライセンス: BSD 3 条項。

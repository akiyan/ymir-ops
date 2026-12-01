# ymir-ops

サターンエミュレーター Ymir の Linux 向けビルドと、SCSP の音声解析、マスター SH-2 の GDB 操作を扱う公開リポジトリです。フォークの既定ブランチ `akiyan` には、上流で選んだ基準コミットの上に独自差分を1コミット載せています。 [本体フォーク](https://github.com/akiyan/Ymir/tree/akiyan)

- [フォークの変更点](ymir_akiyan_fork.md)
- [上流への追従とパッチの更新](docs/upstream-sync.md)

## 準備

CMake、Ninja、C/C++ コンパイラを用意します。Linux の GCC 15.2、CMake 4.2、Ninja 1.13 で確認しています。上流のビルド環境は [Ymir のビルドガイド](https://github.com/ymir-emu/Ymir/blob/fd3e4398bcc535dbc8d932a7a85f97e8a756d6fc/COMPILING.md) を参照してください。

```sh
git clone --branch akiyan https://github.com/akiyan/Ymir.git
git clone https://github.com/akiyan/ymir-ops.git
git -C Ymir submodule update --init --depth 1 --jobs 4 -- \
  vendor/mio vendor/concurrentqueue/concurrentqueue vendor/xxHash/xxHash \
  vendor/lz4/lz4 vendor/libchdr/libchdr vendor/fmt vendor/stb/stb
```

以降のコマンドは2つのチェックアウトを並べたディレクトリで実行します。

## サウンドドライバの再生

`scsp_render` は手元のサウンドドライバとデータを Ymir の SCSP と MC68EC000 で実行します。SH-2 は内蔵の最小 IPL で待機するため、BIOS とディスクは不要です。

```sh
cmake -S ymir-ops/scsp-render -B build/scsp-render -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DYMIR_DIR="$PWD/Ymir"
cmake --build build/scsp-render --parallel 4
```

出力ディレクトリを作成してから、録音秒数と `ADDRESS=FILE` 形式の音源 RAM へのロード指定を渡します。アドレスは16進数の RAM オフセットです。`--` の後には、16進数のバイトをカンマで並べたコマンドか `WAIT=フレーム数` を渡せます。コマンドは音源 RAM の `0x700` に書き込み、先頭バイトがクリアされるまで最大120フレーム待ちます。末尾がコマンドならその書き込み直前、末尾が `WAIT` なら待機後に録音を始めます。どちらも省略すると、音源を30フレーム動かしてから録音します。

```text
scsp_render OUT SECONDS [--slot-records=ADDRESS,SIZE] ADDRESS=FILE... -- [COMMAND...]
```

- `mix.raw` は DSP の出力を含むステレオミックス、`slots.raw` は各サンプルの32スロット分の出力です。ともに 44.1 kHz、ネイティブエンディアンの符号付き16ビット PCM です。
- `frames.txt` は各フレーム終了時の録音サンプル数と、32スロットのレジスタを記録します。
- `keyon.txt` はキーオン時のサンプル位置、スロットマスク、対象スロットのレジスタを記録します。`--slot-records=ADDRESS,SIZE` を指定すると、各レジスタ列の後ろに `/` と音源 RAM のレコードの16進表記を付けます。開始アドレスと1レコードの長さは16進数で、スロット番号順に32レコードが連続しているものとして読み出します。

起動だけを確認する場合は、その場で生成した MC68EC000 の待機ループを使えます。短い無音の PCM とレジスタログが出力されます。

```sh
mkdir -p build/scsp-smoke
printf '\000\007\377\374\000\000\000\010\140\376' > build/scsp-smoke/driver.bin
build/scsp-render/scsp_render build/scsp-smoke 0.1 0=build/scsp-smoke/driver.bin --
```

## GDB

フォークの `ymir-gdb` は POSIX ホストで GDB と標準入出力パイプで接続します。SH-2 対応の GDB を用意します。以下の例では `gdb-multiarch` を使います。

```sh
cmake -S Ymir -B build/gdb -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DYmir_LIBRARY_ONLY=ON -DYmir_ENABLE_GDB=ON -DYmir_ENABLE_TESTS=OFF \
  -DYmir_ENABLE_SANDBOX=OFF -DYmir_ENABLE_YMDASM=OFF -DYmir_ENABLE_IPO=OFF \
  -DYmir_EXTRA_INLINING=OFF -DYmir_ENABLE_UPDATE_CHECKS=OFF -DYmir_ENABLE_DEVLOG=OFF
cmake --build build/gdb --parallel 4 --target ymir-gdb

gdb-multiarch -nx -batch \
  -ex 'set architecture sh2' -ex 'set endian big' \
  -ex 'target remote | exec ./build/gdb/apps/ymir-gdb/ymir-gdb' \
  -ex 'info registers pc r15' -ex stepi -ex 'info registers pc r0' -ex detach
```

内蔵 IPL では最初の PC が `0x20000200`、1命令後の PC が `0x20000202` です。手元のディスクを起動する場合は `target remote` 内の実行コマンドに `--bios /path/to/bios.bin --disc /path/to/disc.cue` を追加します。 [対応する操作と制限](ymir_akiyan_fork.md#マスター-sh-2-の-gdb-操作)

## 公開する内容

汎用のコードと手順はこのリポジトリで、タイトル固有のデータ配置・停止アドレス・検証記録は利用側のプロジェクトで管理します。BIOS、ディスク、音源データ、録音、ログはローカルに置きます。

サウンドレンダラーは GPL-3.0 です。 [ライセンス](COPYING)

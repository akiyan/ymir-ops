# Ymir akiyan フォークの変更点

[Ymir](https://github.com/ymir-emu/Ymir) の上流 `main` のコミット `fd3e4398bcc535dbc8d932a7a85f97e8a756d6fc` に、`akiyan` の差分を1コミット載せています。この基準では、SCSP の再生とスロット出力の検証結果を再現できます。 [基準コミット](https://github.com/ymir-emu/Ymir/commit/fd3e4398bcc535dbc8d932a7a85f97e8a756d6fc)・[フォークの差分](https://github.com/akiyan/Ymir/compare/fd3e4398bcc535dbc8d932a7a85f97e8a756d6fc...akiyan)

## マスター SH-2 の GDB 操作

- `-DYmir_ENABLE_GDB=ON` で、POSIX 向けのヘッドレスフロントエンド `ymir-gdb` を追加します。GDB は子プロセスの標準入出力で接続します。
- マスター SH-2 のレジスタとメモリの読み出し、命令アドレスでの停止、ステップ実行、続行、割り込みに対応します。操作範囲はマスター SH-2 の読み取りと実行制御です。
- 内蔵 IPL で接続を確認できます。`--bios` と `--disc` を渡すと、時計が初期化された状態で BIOS のリセット位置からデバッグできます。

利用方法とプロトコルの範囲は本体にも記載しています。 [本体の GDB ガイド](https://github.com/akiyan/Ymir/blob/akiyan/apps/ymir-gdb/README.md)

音声解析用の `scsp_render` は、このリポジトリから Ymir コアをリンクしてビルドします。SCSP のサンプル出力とトレーサーは上流の API を使います。 [ビルドと使い方](README.md#サウンドドライバの再生)

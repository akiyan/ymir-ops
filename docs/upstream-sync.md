# 上流への追従

`main` は [上流 Ymir の main](https://github.com/ymir-emu/Ymir/tree/main) に追従します。既定ブランチ `akiyan` は、利用に適した上流コミットの直上に独自差分を1コミット載せます。基準は変更点ページに記録します。音声解析への効果と再現性を見て、上流のブランチやリリースから選びます。 [現在の基準と変更点](../ymir_akiyan_fork.md)

1. 本体で `origin` と上流のリモートを fetch し、更新前の `origin/akiyan` の SHA を控えます。利用側で固定した SHA を取得できるよう、このコミットを `akiyan-YYYYMMDD-旧コミットの短縮SHA` の形式のタグで保存します。
2. 選んだ上流コミットを起点に作業ブランチを作り、独自差分を cherry-pick します。差分を追加するときは、そのコミットに amend します。
3. [README](../README.md) の手順で `scsp_render` と `ymir-gdb` をビルドし、音声とトレース、GDB のレジスタ読み出しとステップ実行を確認します。
4. 選んだ基準 SHA と変わった機能を [変更点ページ](../ymir_akiyan_fork.md) に反映し、ops を先に push します。
5. フォークのコミットメッセージを次の URL のみにします。`git rev-parse HEAD^` が選んだ上流の SHA と一致することを確認します。

   ```text
   https://github.com/akiyan/ymir-ops/blob/main/ymir_akiyan_fork.md
   ```

6. `akiyan` は手順1の SHA を指定して `--force-with-lease` で更新し、保存用のタグも push します。利用側では検証に使った `akiyan` のコミットを固定します。

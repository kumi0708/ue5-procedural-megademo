# ビルド手順

1. `Scripts\doctor.ps1` で環境を確認する(不足があると終了コード1)。
2. `Scripts\build.ps1` でエディタ用モジュールをビルドする。
3. `Scripts\generate.ps1` で `Content/Generated` を作る。材質だけなら `-Only Materials`、形状だけなら `-Only Meshes`、宇宙の材質だけなら `-Only Sky`、島だけなら `-Only Land`、超越だけなら `-Only Beyond`(材質だけなら `-Only Hyper`)、帰還だけなら `-Only Return`(材質だけなら `-Only Light`)、生成過程だけなら `-Only Forge`(材質だけなら `-Only Anvil`)。
4. `Scripts\run.ps1` で起動するか、`Scripts\package.ps1` でアプリにする。

ログは `Reports/logs`、撮影は `Reports/shots`、操作テストの結果は `Reports/selftest` に残る。

## 注意

- **空きメモリ:** 足りないとUEを起動せず終了コード3を返す。大きなアプリを閉じて再実行する。
- **初回:** シェーダーのコンパイルに数分から十数分かかる。プラグイン構成を変えた後も同じ。
- **製品版:** UEは `Tests` フォルダを製品版から除外する。アプリに必要なコードを置かない。
- **`ProceduralMegademoEarly`:** 無効にしたNiagaraの変数2つを先に登録するモジュール。消すとクックが失敗扱いになる。

## 速度の計測

`Scripts\benchmark.ps1` は、`-Chapter`(0〜6 各章、7 生成過程、8 全編を実際の速さで)で選んだ範囲を画質ごとに約16秒(8だけは180秒)で再生し、平均FPS・下位1%・GPU時間・メモリを `Reports/benchmark` に記録する。アプリ(`-Exe`)を測るときは、必ず `-Window` を付ける。`-Profile` で処理別の内訳、`-DynamicResolution` で実際の利用時と同じ解像度調整を使う。ほかのプログラムがGPUを使っていると、結果に警告が付く。

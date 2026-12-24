# BEYOND THE EDITOR

[English](README.en.md)

形状、質感、動き、光、音楽のすべてをコードから生成する、Unreal Engine 5のリアルタイム3Dメガデモです。外部の3Dモデル、画像、録音は使っていません。

![起源](Docs/images/origin_galaxy.png)
![創生](Docs/images/genesis_valley.png)
![生命](Docs/images/life_side.png)
![文明](Docs/images/civilization_street.png)
![崩壊](Docs/images/collapse_street.png)
![超越](Docs/images/beyond_gate.png)
![帰還](Docs/images/return_orbit.png)

「起源」「創生」「生命」「文明」「崩壊」「超越」「帰還」の7章、180秒を通して見られます。最後の光は冒頭の光につながり、そのまま繰り返します。

## 生成過程を見る

クジラ、高層ビル、旗艦、門が、曲線から動く姿になるまでを5段階で見られます。線は、作品で使う形そのものを切った輪郭と、その辺です。Gキーか「生成過程」ボタンで切り替えます。

| 1 断面曲線 | 2 ワイヤーフレーム |
|---|---|
| ![断面曲線](Docs/images/generation_curves.png) | ![ワイヤーフレーム](Docs/images/generation_wire.png) |
| **4 マテリアル** | **5 アニメーション** |
| ![マテリアル](Docs/images/generation_material.png) | ![アニメーション](Docs/images/generation_motion.png) |

画像はすべて、このアプリの実際の画面です。

## 起動

1. [Releases](https://github.com/kumi0708/ue5-procedural-megademo/releases/latest) から `BeyondTheEditor-1.0.0-win64.zip` をダウンロードし、すべて展開します。
2. `ProceduralMegademo.exe` を開きます。初回だけ、準備画面が数分続くことがあります(実測で約2分半、2回目以降は約3秒)。

- **必要なもの:** Windows 10 / 11(64ビット)、DirectX 12(シェーダーモデル6)対応のGPU。動作を確認したのはWindows 11とRTX 2060です。
- **警告が出たとき:** アプリに電子署名がないため、Windowsが警告を出すことがあります。
- **起動しないとき:** Microsoftの [Visual C++ 再頒布可能パッケージ(x64)](https://aka.ms/vs/17/release/vc_redist.x64.exe) を入れてください。

左上に常にFPSが出ます。

## 操作

画面下のバーからマウスで操作できます。キー操作は次のとおりです。

| キー | 内容 |
|---|---|
| W A S D / Q E | 移動 / 下降・上昇(自由視点に切り替わります) |
| 右ドラッグ | 見回す |
| ホイール / Shift | 移動の速さ / 加速 |
| C / R | 視点の切り替え / 自動カメラへ戻る |
| Space / F | 停止・再生 / スロー |
| ← → / 1〜7 | 5秒移動 / 章を選ぶ |
| G | 生成過程 / 映像へ戻る(生成過程では1〜5で段階を選ぶ) |
| M / T / H | 音の入・切 / 環境と構成の表示 / 画面表示を隠す |
| F11 / Esc | 全画面 / 終了 |

## 開発

Windows、UE 5.9、Visual Studio 2022(C++)が必要です。エディタのGUIは使いません。

```powershell
.\Scripts\setup.ps1      # 環境確認、ビルド、アセット生成
.\Scripts\run.ps1        # 起動
.\Scripts\test.ps1       # 自動テスト
.\Scripts\selftest.ps1   # 実際のキー・マウス入力による操作テスト
.\Scripts\package.ps1    # Windowsアプリを Packaged\ に作成
```

くわしくは [BUILD](Docs/BUILD.md)、[ARCHITECTURE](Docs/ARCHITECTURE.md)、[TECHNIQUES](Docs/TECHNIQUES.md)、[実装状況](Docs/IMPLEMENTATION_STATUS.md) を参照してください。

## 使っている技術

- **形状:** 断面の掃引、距離関数、マーチング四面体法で作り、Naniteで描画
- **動き:** 時刻だけで決まる式を頂点シェーダーで計算。どの時刻へ飛んでも同じ絵になる
- **光:** Lumen、Virtual Shadow Maps、TSR
- **音楽:** 180秒の曲を波形合成だけで作り、映像の時計に合わせる

## 速さ

RTX 2060 / Core i7-9750H / 1080pの実測です(平均FPS / 下位1%)。

| 章 | 中 | 高 | 最高 |
|---|---|---|---|
| 起源 | 129 / 92 | 75 / 52 | 29 / 18 |
| 創生 | 123 / 90 | 77 / 52 | 31 / 21 |
| 生命 | 118 / 90 | 73 / 61 | 30 / 26 |
| 文明 | 156 / 118 | 89 / 73 | 35 / 32 |
| 崩壊 | 135 / 106 | 65 / 52 | 26 / 21 |
| 超越 | 147 / 110 | 102 / 76 | 49 / 38 |
| 帰還 | 121 / 99 | 90 / 65 | 47 / 40 |

## 既知の制約

- 動作を確認したPCは上の1台だけです。
- 創生の雲の縁に細かい粒が見えます。
- 生成過程では、形の端が一瞬画面の外に出ることがあります。

## ライセンス

ソースコードは [MIT License](LICENSE) © 2026 shiraiAtu

この作品はUnreal® Engineを使用しています。Unreal® は、米国およびその他の国におけるEpic Games, Inc.の商標または登録商標です。Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.

# 開発者向け情報

遊び方は [README](../README_jp.md) を参照してください。

## 構成

| 場所 | 内容 |
|---|---|
| `src/data` | ディスク、圧縮、GS メモリ、コース、車、路面、画面の図柄などの読み込み |
| `src/audio` | 音源(ADPCM、エンベロープ、残響)と音楽 |
| `src/render` | 描画(GLSL。Vita では vitaGL が変換) |
| `src/game` | 車両挙動、ライバル、メニュー、レース画面、セーブ、リプレイ、進行 |
| `src/platform` | Vita 本体と Mac の検証用プログラム |
| `tests` | テスト |
| `sce_sys` | Vita のアイコンと LiveArea の画像 |

ゲームのデータはリポジトリに入れないでください。

## Vita 版のビルド

[vitasdk](https://vitasdk.org/) と、そのパッケージの vitaGL、libmathneon、SceShaccCgExt、taihen が必要です。

```sh
cmake -S . -B build-vita -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
cmake --build build-vita
```

`build-vita/RidgeRacerV-Revival.vpk` ができます。vitaShaRK は使いません。vitaGL が求める同名の関数は `src/platform/shark` にあります。

`-DCMAKE_CXX_FLAGS=-DRRV_SELFTEST` を付けると、全コースを切り替えてから自動走行し、8 秒ごとの FPS と処理時間を `log.txt` に書く検証版になります。

Vita3K では `libshacccg.suprx` を `ur0:data/`、`ux0:data/`、`ux0:data/RRV/` のどれかに置きます。

## Mac の検証用プログラム

画面外に描画し、自動運転で PPM 画像を保存します。

```sh
cmake -S . -B build
cmake --build build
./build/rrv_headless disc.bin out/shot 0 0 60 5
```

引数は、ディスクイメージ、出力名、コース(0〜6)、車、秒数、撮影間隔(秒)の順です。主な環境変数は次のとおりです。

| 環境変数 | 内容 |
|---|---|
| `RRV_BOOT=1` | namco ロゴから開始 |
| `RRV_NAMCO=1` / `RRV_OPENING=1` / `RRV_TITLE=1` | ロゴ / オープニング / タイトルから開始 |
| `RRV_INTRO=1` / `RRV_ENDING=1` | イントロダクション / エンディングから開始 |
| `RRV_MENU=1` | メインメニューから開始 |
| `RRV_WAIT_LOAD=1` | NOW LOADING が終わってからフレームを数える |
| `RRV_KEYS=600s,700d,820a` | 指定したフレームでキーを押す |
| `RRV_SLIDE=1` | 時々滑らせる |
| `RRV_SAVE=ファイル名` | セーブを読み書きする |
| `RRV_PCM=ファイル名` | 音を 48 kHz、16 bit ステレオで保存 |
| `RRV_SONG=1〜15` | 曲を選ぶ(15 は曲なし) |

`RRV_KEYS` のキーは、`s`: START、`a`: ○、`b`: ×、`c`: △、`q`: □、`u` `d` `l` `r`: 上下左右、`Q` `E`: L / R です。

## 元のゲームとの比較

車両とライバルの計算は、元の命令列をインタプリタで動かし、毎フレーム同じ状態から 1 フレーム進めて比べました。

- **車両**: 7 コース × 12 車 × 2 通りの運転(各 3000 フレーム、計約 50 万フレーム)で、許容差を超えた項目は延べ 84 件です。中身を調べたものは、接地や壁との接触の判定が丸めの差で 1 フレームずれたものでした。
- **ライバル**: 13 台、3000 フレームで、約 1 mm の差で一致します。例外は、判定の境目のちょうど上にある 1 フレームです。

PS2 の FPU とは丸めが違うため、長く走らせると軌跡は元と少しずつ離れます。`vehicle.cpp`、`rival.cpp`、`road.cpp`、`courseintro.cpp` は計算の順序を保つため、Vita 版でも `-fno-fast-math` でコンパイルします。

## リプレイの互換性

リプレイのファイルには位置ではなく、レースの条件とフレームごとの操作が入っています。車やライバルの計算を変えると古いファイルは同じ走りにならないので、`src/game/replayfile.cpp` の `kReplayVersion` を上げてください。

## リリース

GitHub Actions([release.yml](../.github/workflows/release.yml))が VPK をビルドします。

| きっかけ | 結果 |
|---|---|
| `main` か `beta/…` へのプルリクエストを作成・更新 | ビルドのみ(VPK は Actions の成果物) |
| `release/v1.00` のようなブランチを `main` へマージ | 正式リリース(番号はブランチ名のとおり) |
| そのほかのブランチを `main` へマージ | 正式リリース(番号は自動) |
| `beta/…` のブランチをマージ、または `beta/…` へマージ | ベータ(プレリリース) |

正式リリースの番号を指定するときは、ブランチ名を `release/vN.NN` にします。形が違うときや、その番号が正式リリース済みのときは、ビルドの前に失敗します。それ以外の番号は、既存のタグから [next-version.sh](../.github/next-version.sh) が決めます。

- **ベータ**: 直前の番号から 0.10 上げます(`v0.20-beta` の次は `v0.30-beta`)。
- **正式リリース**: 直前のベータと同じ番号です(`v0.30-beta` の次は `v0.30`)。その番号が正式リリース済みなら 0.10 上げます。

`main` への直接のプッシュや、マージせずに閉じたプルリクエストではリリースしません。

## エージェント用の設定

コーディングエージェントの出力を短くするために rtk を使っています。使う場合は先にインストールしてください。

```sh
brew install rtk
```

MacPorts では `sudo port install rtk` です。

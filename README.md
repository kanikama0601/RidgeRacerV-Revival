# Ridge Racer V Revival (PS Vita)

リッジレーサーV(日本版 SLPS-20001)のコースと車を、**手持ちのディスクイメージから実行時に読み込んで** PS Vita で走らせる C++ 製のネイティブエンジンです。エミュレータでも再コンパイルでもありません。このリポジトリにゲームのデータは含まれません。

## できること

- 7 コースと 16 台(各 3 タイプ)をディスクイメージから読み込み
- 960x544 のワイド描画。可視ブロック表は 4:3 用なので、隣の方位も合わせて表示
- 60Hz 固定の走行処理、ドリフト、壁との接触、自動変速
- 3 周のタイムアタック、カメラ 3 種

## まだ無いもの

- 音(エンジン音、BGM)、ライバルカー、グランプリ、元のメニュー、セーブ
- 元のゲームの挙動計算。今の操作感は独自の近似です
- 車の映り込み、ゼッケン、路面の反射パス

## 確認の状況

| 項目 | 結果 |
|---|---|
| Mac 上での描画と自動運転(全 7 コース) | 確認済み |
| VPK のビルド | 確認済み |
| Vita3K でのシェーダのコンパイル、メニューと走行の表示 | 確認済み |
| Vita3K での全コースの切り替え(2 巡)と自動走行 | 確認済み。走行中は約 60FPS(Intel Mac) |
| **実機での動作と 60FPS** | **未確認**(エミュレータの速度は実機の速度を示しません) |

1 画面の負荷は、自動運転で計測した最大値で約 54,000 三角形・約 70 ドローコールです。

## Vita での遊び方

1. 自作ソフトを起動できる Vita に、自分の本体から取り出した `libshacccg.suprx` を `ur0:data/` へ置く(`ux0:data/` や `ux0:data/RRV/` でも可。Vita3K も同じ)
2. `RidgeRacerV-Revival.vpk` をインストールする
3. 自分のディスクから作ったイメージ(`.bin` の MODE2/2352 か `.iso`)を `ux0:data/RRV/` へ置く
4. 起動する。失敗したときの内容は `ux0:data/RRV/log.txt` に残る

| 操作 | 走行中 | 選択画面 |
|---|---|---|
| 左スティック / 左右 | ハンドル | コース(左右キー) |
| 上下 | - | 車 |
| × / R | アクセル | ×: 決定 |
| □ / L | ブレーキ | □: タイプ変更 |
| △ | カメラ | - |
| START | ポーズ | 決定 |
| SELECT を押しながら △ | FPS などの表示 | 同左 |

曲がりながらブレーキを踏むか、アクセルを抜くとドリフトします。

## ビルド

Vita 版(vitasdk と、そのパッケージの vitaGL・libmathneon・SceShaccCgExt・taihen が必要):

```sh
cmake -S . -B build-vita -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
cmake --build build-vita
```

vitaShaRK は使いません。vitaGL が求める同名の関数は `src/platform/shark` にあります。

`-DCMAKE_CXX_FLAGS=-DRRV_SELFTEST` を付けると、全コースを切り替えてから自動走行し、8 秒ごとの FPS を `log.txt` に書く検証版になります。

Mac の検証用プログラム(画面外に描画し、自動運転で PPM 画像を保存):

```sh
cmake -S . -B build && cmake --build build
./build/rrv_headless disc.bin out/shot 0 0 60 5
```

## 構成

- `src/data` ディスク、圧縮、GS メモリ、コース、車、路線の読み込み
- `src/render` 描画(GLSL。Vita では vitaGL が変換)
- `src/game` 車両挙動と進行
- `src/platform` Vita 本体と Mac の検証用プログラム

コードは MIT ライセンスです。vitaGL は LGPL-3.0 です。ゲームとその素材の権利は各権利者にあります。本プロジェクトは権利者と無関係です。

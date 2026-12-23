<div align="center">

<img src="sce_sys/icon0.png" width="128" alt="Ridge Racer V Revival のアイコン">

# Ridge Racer V Revival

**リッジレーサーV を PS Vita で走らせる、C++ 製のネイティブエンジン**

[ダウンロード](https://github.com/kanikama0601/RidgeRacerV-Revival/releases/latest) ・ [導入方法](#導入方法) ・ [操作方法](#操作方法) ・ [開発者向け情報](docs/DEVELOPMENT.md)

[English](README.md) | **日本語**

</div>

---

PS2 版『リッジレーサーV』(日本版 SLPS-20001)のデータを、**自分のディスクから作ったイメージ**から実行時に読み込んで動かします。エミュレータではなく、元のゲームの処理を読み解いて C++ で書き直したものです。

> [!IMPORTANT]
> ゲームのデータは、このリポジトリにも配布している VPK にも含まれていません。遊ぶには、自分で所有しているディスクから作ったイメージが必要です。

## 特長

- **元のゲームに基づく挙動** — 車両、ライバル、カメラの計算を、元と同じ式と順序で 1/60 秒ごとに実行
- **960×544 のワイド表示** — レースもメニューも Vita の画面に合わせて表示
- **7 コースと 27 台** — 昼・夕方・夜の時間帯、逆走、塗装の変更にも対応
- **演出も収録** — オープニング、イントロダクション、エンディング、実況、電光掲示板、リプレイ
- **RIDGE CITY FM** — DJ と楽曲を、走る車を眺めながら楽しめるミュージックプレーヤー

### この移植で追加したもの

- リプレイの保存(10 件まで)と再生
- タイムアタックの時間帯の選択
- ボタン割り当てとスティックの遊びの変更
- RIDGE CITY FM で追いかける車の切り替え

## ゲームモード

| モード | 内容 | 選べるようになる条件 |
|---|---|---|
| GRAND PRIX | ライバル 13 台と競い、GP の優勝を目指す | 最初から |
| TIME ATTACK | 3 周のタイムを競う | 最初から |
| FREE RUN | 周回数の制限なしで走る | 最初から |
| DUEL | ライバルとの 1 対 1 | タイムアタックで、同じライバルの記録を STANDARD と EXTRA の両方で抜く |
| DUEL(BATTLE ROYAL) | 4 台のライバルとの対戦 | DUEL で 4 人全員に勝つ |
| 99 TRIAL | 99 周の耐久レース | BATTLE ROYAL に勝つ、または通算 999 km 走る |
| PAC-MAN | 4 台のゴーストとの対戦 | 通算 3,000 km 走り、グランプリを順番どおりに 2 つ優勝する |

このほか、DESIGN、GARAGE、RECORD も使えます。車やエンジンは、元のゲームと同じくレースの結果に応じて増えます。

## 導入方法

### 必要なもの

- HENkaku / Ensō などを導入済みの PS Vita
- `libshacccg.suprx`(未導入の場合は[こちらのガイド](https://cimmerian.gitbook.io/vita-troubleshooting-guide/shader-compiler/extract-libshacccg.suprx)を参照)
- 日本版『リッジレーサーV』(SLPS-20001)の、自分のディスクから作ったイメージ(`.iso`、または MODE2/2352 の `.bin`)

### 手順

1. [Releases](https://github.com/kanikama0601/RidgeRacerV-Revival/releases/latest) から VPK をダウンロードし、VitaShell などでインストールします。
2. ディスクイメージを `ux0:data/RRV/` に 1 つだけ置きます。ファイル名は自由です。
3. LiveArea から起動します。

```text
ux0:data/RRV/
├── (ディスクイメージ).iso または .bin   ← 自分で置く
├── save.dat, save2.dat, save3.dat       セーブデータ
├── replay01.dat 〜 replay10.dat         保存したリプレイ
└── log.txt                              動作ログ
```

> [!NOTE]
> オートセーブはありません。SELECT GAME MODE の SAVE で保存してください。

## 操作方法

### レース中

| ボタン | 操作 |
|---|---|
| 左スティック / 方向キー左右 | ハンドル |
| `×` | アクセル |
| `□` | ブレーキ |
| `R` / `L` | MT: シフトアップ / シフトダウン<br>AT: アクセル / ブレーキ |
| `△` | 視点の切り替え |
| `START` | ポーズ |

ハンドルと `START` 以外は、OPTION の CONTROLLER で変更できます。

### メニュー

| ボタン | 操作 |
|---|---|
| 方向キー | 選択 |
| `○` | 決定 |
| `×` | 戻る |
| `□` | 塗装の変更(車の選択画面) |

### リプレイ

| ボタン | 操作 |
|---|---|
| `△` | カメラの切り替え |
| `□` | リプレイを保存 |
| `START` | 終了 |

保存したリプレイは OPTION の REPLAY から再生・削除できます。10 件すべて埋まっているときは、もう一度 `□` を押すと一番古いものと入れ替わります。

`SELECT` を押しながら `△` を押すと、FPS などの表示を切り替えられます。

### 走り方のコツ

- **ドリフト**: 時速 120 km 以上でアクセルを抜く(またはブレーキを踏む)と同時にハンドルを切ると滑り出します。滑ったらアクセルを踏み直し、逆ハンドルで戻します。滑りやすさは車ごとに違います。
- **スタート**: 合図の約 0.5 秒前からアクセルを踏むと速く出られます。早すぎると空転して遅れます。

## 困ったとき

| 症状 | 確認すること |
|---|---|
| `Shaders could not be compiled.` と出る | `libshacccg.suprx` が `ur0:data/` にあるか |
| `No disc image found.` と出る | `ux0:data/RRV/` に `.iso` か `.bin` があるか |
| `not a PlayStation 2 disc image` などと出る | イメージが壊れていないか、日本版のものか |

解決しないときは、`ux0:data/RRV/log.txt` の内容を添えて [Issues](https://github.com/kanikama0601/RidgeRacerV-Revival/issues) へお知らせください。ディスクイメージなど、ゲームのデータは添付しないでください。

## 既知の制限

- VS(対戦)は遊べません。
- 日本版(SLPS-20001)以外のディスクでの動作は確認していません。
- 開発中の動作確認は主に Mac と Vita3K で行っています。
- 一部の描画や音には、元のゲームとの細かな違いがあります。

## 開発

ビルド方法、検証用プログラム、リリースの仕組みは [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) にまとめています。

## ライセンスと権利表記

このリポジトリのコードは [MIT ライセンス](LICENSE)です。描画に使用している [vitaGL](https://github.com/Rinnegatamante/vitaGL) は LGPL-3.0 です。

『リッジレーサーV』とその素材の権利は、各権利者に帰属します。本プロジェクトは非公式のもので、権利者とは関係ありません。

# SnowPastel Shade Viewer

Second Lifeの画面にエフェクトを加え、撮影時の画作りを扱う実験Viewer。

**現在は調査・開発準備の段階です。Viewerの機能実装や、このプロジェクトとしてのビルド・撮影検証はまだ行っていません。**

## 目指す機能

- 色調・LUT・光のにじみ・周辺減光などのリアルタイム画面効果。
- 範囲を指定するモザイク・ぼかしと、対象アバターへの追従。
- 顔付近へのピント追従。カメラの構図を動かす操作とは分ける。
- 効果の順番・強さ・プリセットの操作と、撮影画像への反映。

上記は構想で、利用可能な機能の一覧ではありません。既存ReShade/GShadeプリセットの完全互換は未決定です。

## 画面効果の基本方針

**追加する画面効果はワールドだけに適用し、装着HUD・パネル・文字などのUIには効果をかけないことを標準にします。**

描画順は「ワールド → 画面効果 → 装着HUD → パネル・文字などのUI」を基本とし、HUDとUIの色・鮮明さ・操作上の読みやすさを保ちます。通常表示に加え、静止画保存や動画録画に使う画面でも同じ方針で検証します。これは2026-11-27に確認した開発方針で、実装済みの機能ではありません。

## 開発の入口

1. [調査の結論と構成案](docs/research/解析と構成案.md)を読む。
2. [開発手順](docs/DEVELOPMENT.md)に従って、固定コミットのソースを用意する。
3. [最初の実験と検証項目](docs/ROADMAP.md)から、実装する範囲を決める。
4. 効果や素材を採用するときは[上流コード・素材の条件](docs/THIRD_PARTY.md)を確認する。

起点は公式Viewer **26.5.0**、コミット`c74c2c9bcbee16aef25b47487fb3211d4d5fe238`。既存の複数ビューViewerやHTML UI Viewerとは独立して評価します。

## ソースの準備

GitとPython 3.12以降を用意し、このリポジトリを取得したディレクトリーで実行します。

```powershell
python tools/fetch_sources.py
python tools/fetch_sources.py --verify
```

標準ではViewerとビルド補助の3リポジトリを`sources/`へ取得します。参照用のReShade等も読む場合:

```powershell
python tools/fetch_sources.py --references
python tools/fetch_sources.py --references --verify
```

このスクリプトはソース取得と確認だけを行います。パッケージのインストール、上流スクリプトの実行、ビルド、Viewer起動、ログインは行いません。`sources/`はGit管理対象外で、取得元とコミットを[sources.lock.json](sources.lock.json)で固定します。

## 構成

```text
README.md                 プロジェクトの入口
AGENTS.md                 作業の前提と境界
sources.lock.json         ソースの取得元・固定コミット
docs/DEVELOPMENT.md        開発環境と次に実施する作業
docs/ROADMAP.md            初回実験の範囲と検証項目
docs/THIRD_PARTY.md        上流コード・素材の扱い
docs/research/             2026-11-27の解析・目録・検証用ハッシュ
tools/fetch_sources.py    固定版ソースの取得・確認
sources/                  ローカル取得物（Git管理対象外）
work/                     実装用コピー／worktree（Git管理対象外）
artifacts/                ビルド・検証出力（Git管理対象外）
```

## 配布について

ViewerコードのLGPL、利用する効果・共通部品・画像素材の個別条件、Linden Labの第三者Viewer規約に従って配布する構成を検討します。公開されているプリセットやLUTを、そのまま製品へ同梱できるとは扱いません。本リポジトリに上流のシェーダー・プリセット・画像素材・Viewer実行ファイルは同梱していません。

本プロジェクトはLinden Labによる提供・サポートではありません。

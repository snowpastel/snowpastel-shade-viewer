# 第3実験Viewerの準備：撮影エフェクトのソース取得と解析

2026年11月27日（日本時間）。今回の依頼は、撮影エフェクトを内蔵する第3の実験Viewerに向けたソース取得・分析。既存の複数ビュー版とHTML UI版への統合作業ではない。

## 保存先

SnowPastel Shade Viewerの開発資料として、PJ0225の2026-11-27調査を移した。取得時の検証結果と現在の開発状態は区別する。プロジェクトの入口は[ルートREADME](../../README.md)、ソースを再取得する手順は[開発手順](../DEVELOPMENT.md)参照。

## 結果と入口

ReShade本体、共通シェーダー、qUINT、GShadeの公開シェーダー、ipsuShadeのプリセットを新規取得した。取得済みの公式Viewer 26.5と照合し、挿入位置、プリセット構造、部分モザイク、顔付近へのピント追従、撮影時の注意点を整理した。

**[解析と構成案](解析と構成案.md)**を次の検討の入口にする。採用方式や初回実装の確定ではなく、ソースで確認した事実と提案を分けた準備資料である。

- [取得元・コミット・整合性の記録](sources.json)
- [取得した追跡ファイルのSHA-256](file_hashes.json)
- [シェーダー／ヘッダーの目録](shader_inventory.json)
- [プリセットの有効な効果・不足ファイルの目録](preset_inventory.json)
- [目録作成・ハッシュ照合スクリプト](audit_sources.py)

## 取得したもの

保存先はPJ0225の`sources/`以下。コミットは省略せず`sources.json`に記録した。ブランチ名は取得時の参照名で、今後も同じ内容を指す保証には使わない。

| 対象・保存先 | 参照と取得コミット | 展開した追跡ファイル数 | 用途 |
|---|---|---:|---|
| [ReShade](https://github.com/crosire/reshade) → `sources/reshade-6.8.0/` | `v6.8.0` / `18deaa52de0c425a78b329e9cb3c497281cd00ec` | 437 | 本体、FXコンパイラー、実行部、設定読込 |
| [ReShade共通シェーダー](https://github.com/crosire/reshade-shaders) → `sources/reshade-shaders-slim/` | `slim` / `fd0022170615ce0d8162d219bff07232fa6dd84f` | 16 | 共通定義、色・深度の入力、FX仕様 |
| [qUINT](https://github.com/martymcmodding/qUINT) → `sources/quint/` | `master` / `98fed77b26669202027f575a6d8f590426c21ebd` | 11 | Bloom、DoF、色調整、深度依存処理の参考 |
| [GShade公開リポジトリ](https://github.com/Mortalitas/GShade) → `sources/gshade-reference/` | `master` / `1faaafb252099ff7aebaa7aebba0f7c9b4b26397` | 392 | 部分モザイク等の公開シェーダーと条件 |
| [ipsuShade](https://github.com/ipsusu/ipsuShade) → `sources/ipsushade-reference/` | `master` / `e14388f190e1dc5de460ae11e7f0e9b780c8f308` | 60 | FF14向けプリセットの実例 |

比較対象の公式Viewerは、既存の`sources/secondlife-viewer-26.5/`、コミット`c74c2c9bcbee16aef25b47487fb3211d4d5fe238`。9,405追跡ファイルを目録とハッシュ照合に含めた。公式ソースや既存の実験コードは編集していない。

### 取得範囲

- 全て履歴を深さ1に限定した。ReShade本体はタグ固定。他は取得コミットを記録して固定の参照として扱う。
- ReShadeの11個のサブモジュールは初期化していない。依存物込みのビルド可能な一式を取得したとは扱わない。
- GShadeはsparse checkoutとpartial cloneを使用し、ルートのREADME・LICENSE・GShade.ini、`Shaders/`、`ComputeShaders/`を選択。222追跡ファイルは未展開。
- ipsuShadeも同方式で、README・LICENSE、`reshade-presets/`、`reshade-shaders/Shaders/`を選択。91追跡ファイルは未展開。
- 画像テクスチャー群は今回の展開対象外。LUT等を必要とする効果の実行用パッケージではない。partial cloneのため、未取得のblobを後で読む操作には追加の通信が発生し得る。
- GShadeの保存物は公開シェーダー・関連資料であり、独自ランタイム全体の公開ソースを取得したという意味ではない。

### 使用した取得方法

全cloneに次のオプションを付け、ソース内のスクリプトやサブモジュールを実行・取得しなかった。

```powershell
git -c core.hooksPath=NUL -c core.longpaths=true -c core.fsmonitor=false -c submodule.recurse=false -c maintenance.auto=false -c gc.auto=0 clone --depth 1 --single-branch --no-recurse-submodules --branch <参照名> <取得元> <新規保存先>
```

GShadeとipsuShadeには`--filter=blob:none --sparse`を追加し、続いて上記ディレクトリーを`git sparse-checkout set --no-cone`で指定した。正確な取得元・参照・対象コミットは`sources.json`参照。

最初の通常権限での`git ls-remote`はDNS解決の制限で失敗した。ネットワークアクセスの権限を付けた再実行で参照照合と取得に成功した。承認拒否による残作業はない。

## 検証したこと

- 新規5リポジトリと既存ViewerのHEADが記録したコミットに一致。
- 全6リポジトリで`git status --porcelain=v1 --untracked-files=all`が空。
- 全6リポジトリで`git fsck --full`が成功。partial cloneでは未取得のpromisor blobを全て取得・検査したという意味にはならない。
- 展開した追跡ファイル10,321件のSHA-256を保存し、最後に`--verify`で再照合。
- シェーダーと共通ヘッダーは重複を含む414ファイル。これはエフェクト種類数ではない。
- ipsuShadeはINI 53件のうち、有効な`Techniques`があるプリセット49件、注記用INI 4件。

再照合（調査対象の6リポジトリをsources/へ取得した場合。上流ソースのコードは実行しない）:

```powershell
python docs/research/audit_sources.py --verify
```

スクリプトの通常実行は目録JSONを更新する。`--verify`は保存済みハッシュ、HEAD、作業ツリーを読み取り照合する。シェーダーの目録はテキスト走査で、コメント・条件分岐・マクロを評価したコンパイル結果ではない。

Viewerの改修・ビルド・起動・ログイン、エフェクトの実行、性能測定、画像や動画の撮影、外部への再配布は今回実施していない。

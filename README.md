# SnowPastel Shade Viewer

[**Windows x64 試用版 26.5.0.1 r3 をダウンロード（ZIP）**](https://github.com/snowpastel/snowpastel-shade-viewer/releases/download/v26.5.0.1-r3/SnowPastel-Shade-Viewer-26.5.0.1-win64-r3.zip)　[試用前のご案内](#試用前のご案内)

SnowPastel Shade Viewerは、Second Lifeのワールドに画面効果を加えて、その場で見ながら撮影できるViewerです。アバターが動いても顔のモザイクを追従させたり、顔にPNG画像を重ねたりできます。装着HUDや操作パネルは効果をかけた後で描画されます。

![複数のアバターの顔に画像を重ね、体の一部にぼかしとモザイクをかけたワールドの撮影例](tracking-preview.png)

部位ごとに画像・ぼかし・モザイクを組み合わせた例です。部位追従の開発版で撮影しました。

## 初めて起動する

1. Windows x64用ZIPを、新しい書き込み可能なフォルダーにすべて展開します。
2. 展開したフォルダーの一番上にある **SnowPastel Shade Viewer.exe** をダブルクリックし、Second Lifeにログインします。
3. 初期設定では自分の顔にモザイクがかかります。**ワールド → 画面効果 → SnowPastel → 部位追従** を開き、使いたいプリセットをダブルクリックしてください。
4. **ワールド → ReShade詳細** で選択中の効果を開くと、モザイクの粒の幅、範囲の大きさ・位置・形、境目の柔らかさなどを調整できます。

## r3で使える画面効果

186本のプリセットを収録しています。部位追従はモザイク・ぼかし・画像が各15本。自分だけ・自分以外・全員のいずれに適用するかを選び、顔・胸・股間・全体・3か所を指定できます。距離に応じてモザイクの粒、ぼかしの強さ、画像の不透明度を変えられます。

写真の色調、丸ドットなどのフィルターに加え、雨のしずく、陽炎、画面の揺れなどのゲーム演出も20本あります。撮影にはViewerのスナップショットを使います。

### 顔のモザイクとぼかし

| 元画像 | モザイク | ぼかし |
|:---:|:---:|:---:|
| ![加工前のアバターの顔](face-original.png) | ![同じ顔をモザイクの四角い粒で覆った例](face-mosaic.png) | ![同じ顔にぼかしをかけた例](face-blur.png) |

同じ静止画の顔に範囲を固定し、r3の「自分の顔_モザイク」と「自分の顔_ぼかし」を初期設定で適用しました。どちらも「ワールド → 画面効果 → SnowPastel → 部位追従」から選べます。

### 特殊効果の作例

同じアバターの顔画像を、r3の3つのプリセットで描画した例です。「ワールド → 画面効果 → SnowPastel → 特殊効果」から選べます。

| カラーポスター | 網点 | ブラウン管 |
|:---:|:---:|:---:|
| ![顔の色を明暗のはっきりした色面に分けた例](effect-poster.png) | ![顔の明暗を色のついた細かな網点で表した例](effect-halftone.png) | ![顔に走査線と画面端の丸みを加えた例](effect-crt.png) |

## 試用前のご案内

- **対応環境と制限**　配布している実行ファイルはWindows x64用です。追従範囲はアバターの骨格から計算するため、体形やポーズによって位置の調整が必要です。遮蔽物の後ろでも加工が重なる場合があります。霜の表現は試作段階で、動画録画への反映は未確認です。
- **保存先と通信**　付属ランチャーは展開先の `UserData` に設定・ログ・キャッシュを保存します。ログインやワールド表示にはSecond Lifeのサービスと通信し、組み込みのReShadeはGitHubでバージョンを確認します。[利用案内とプライバシー方針](https://github.com/snowpastel/snowpastel-shade-viewer/releases/download/v26.5.0.1-r3/READ-BEFORE-INSTALL.html)
- **提供元**　公式Viewer 26.5を基にSnowPastelが改変した試用版です。個別サポートは提供していません。This software is not provided or supported by Linden Lab, the makers of Second Life.

## ソースとビルド

r3の対応ソースにはViewer本体、組み込みReShade、追従エフェクト、プリセット、Windows用ランチャーが含まれます。GitHubで[Viewer本体](src/viewer/indra)、[部位追従の実装](src/work/shared-tracking)、[エフェクトとプリセット](src/effects)を閲覧できます。再ビルドする場合は[Windows用ビルド手順](src/BUILD.txt)を参照してください。[r3対応ソース（ZIP）](https://github.com/snowpastel/snowpastel-shade-viewer/releases/download/v26.5.0.1-r3/SnowPastel-Shade-Viewer-26.5.0.1-win64-r3-sources.zip) ／ [リリースとSHA-256](https://github.com/snowpastel/snowpastel-shade-viewer/releases/tag/v26.5.0.1-r3)

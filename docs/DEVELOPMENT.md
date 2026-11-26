# 開発を始める

2026-11-27。今回用意したのは調査資料、固定版ソースの取得手順、初回実験の計画。SnowPastel Shade Viewerとしての機能実装・ビルドは未実施。

## 1. 固定版ソースを用意する

GitとPython 3.12以降を使用する。リポジトリのルートから:

```powershell
python tools/fetch_sources.py
python tools/fetch_sources.py --verify
```

標準の取得対象は次の3件。[sources.lock.json](../sources.lock.json)に完全なコミット番号を記録している。

| 取得先 | 用途 |
|---|---|
| sources/secondlife-viewer-26.5 | 公式Viewerの変更していない基準 |
| sources/build-variables | 公式ビルド変数 |
| sources/master-message-template | 公式通信テンプレート |

他のPCから取得した基準ソースがローカルにある場合は、各リポジトリ名のフォルダーが並ぶ場所を指定できる。

```powershell
python tools/fetch_sources.py --local-cache 'C:/path/to/source-cache'
```

存在するリポジトリはHEADと変更の有無を確認し、不一致なら停止する。既存の作業ツリーをreset・削除・上書きしない。新規取得は固定コミットへdetached HEADでcheckoutする。上流のhooksやサブモジュールを自動実行・取得しない。

参照ソースは`--references`で追加取得する。GShadeとipsuShadeではシェーダー・資料・プリセットだけを展開し、画像素材は展開しない。ReShadeのサブモジュールは未取得なので、ReShade全体を直ちにビルドできる状態ではない。

## 2. 実装用の作業コピーを分ける

基準のsources/を保ち、実装はwork/の別コピーで行う。例:

```powershell
git -c core.hooksPath=NUL clone --no-hardlinks sources/secondlife-viewer-26.5 work/viewer
git -C work/viewer switch -c codex/shade-first-pass
```

これは実装を開始するときの例で、今回の準備では実行していない。Viewerの変更をpatchや生成スクリプトで保存するか、派生Viewerのソースツリーを管理するかは、最初の実装範囲に合わせて決める。work/だけに変更を残して作業を完了しない。

## 3. Windowsのビルド環境

同じ基準コミットを使った別の検証では、Visual Studio 2022 Build Tools、MSVC 19.44、Windows SDK 10.0.26100.0、VS付属CMake 3.31.6、Python 3.12.10、autobuild 3.10.2でビルド・付属テスト119件の成功記録がある。これは本プロジェクトのビルド成功を示さない。

次の実装時に、使用するPCのパスとツールの版を確かめて構成コマンドを作る。Viewerソースと依存物の階層が深いため、Windowsでは短い作業パスを使う必要がある場合がある。既存の開発環境や別Viewerのビルド出力を、このプロジェクトの出力先として上書きしない。

日本語Windowsでは、autobuildのVS検出時の文字コードと、llfile_test.cppのUnicodeファイル名の扱いについて既知の調整記録がある。無条件で既存のPython環境や上流テストを書き換えず、該当する場合に差分を保存して対応する。

一般的な入口は[公式Windowsビルド手順](https://wiki.secondlife.com/wiki/Build_the_Viewer_on_Windows)。この準備では依存物インストール、構成、コンパイル、テスト実行、Viewer起動を自動化していない。

## 4. 調査を再利用する

- [解析と構成案](research/解析と構成案.md): 実装方式、描画への挿入位置、顔へのピント追従、撮影の論点。
- [取得記録](research/README.md): 取得対象と検証範囲。
- [shader_inventory.json](research/shader_inventory.json): マクロ展開前のテキスト目録。対応機能の確定にはコンパイルと実行の確認が必要。
- [preset_inventory.json](research/preset_inventory.json): 有効な効果と並び順を区別した目録。

全6件の調査対象を取得した場合、原記録の作業ツリーハッシュは次で照合できる。

```powershell
python docs/research/audit_sources.py --verify
```

原記録はWindowsのcheckoutされたファイルのハッシュなので、改行設定や別OSでの展開によりGitコミットが同じでも一致しない場合がある。まずfetch_sources.pyで固定コミットと作業ツリーの状態を確認する。audit_sources.pyを`--verify`なしで実行すると、保存した研究目録JSONを更新する。

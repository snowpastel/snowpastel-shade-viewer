"""Repair the sealed 126-preset release without mixing in later experiment files."""
import argparse
import configparser
import copy
import hashlib
import json
from pathlib import Path, PurePosixPath
import zipfile

from build_viewer_distribution import DISTNAME, ROOT, OUT
from package_viewer_sources import repair_from_archive

ORIGINAL = 'SnowPastel-Shade-Viewer-26.5.0.1-win64'
EXPECTED_BINARY = '6e50b0474a53b27cdb8c3e21a872f0007b0d4351687f9f305587fa5125b503cf'
EXPECTED_SOURCE = '84ffe96a4f44d9b8214a99cc9dec0d0f68fe6ba4ac796ec8fb088c81f253c4b9'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def disclosure_page(downloads):
    links = ('<p class="downloads"><a href="'+DISTNAME+'.zip">Windows x64 配布ZIP</a> · '
             '<a href="'+DISTNAME+'-sources.zip">対応ソースZIP</a> · '
             '<a href="SHA256SUMS.txt">SHA-256</a></p>') if downloads else (
             '<p>再配布時は、外側の同名HTMLを本体ZIP・対応ソースZIPと同じ場所に置き、'
             'ダウンロード前に閲覧する案内にしてください。</p>')
    return '''<!doctype html>
<html lang="ja"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>SnowPastel Shade Viewer — 配布前の説明</title>
<style>body{font:16px/1.8 system-ui,sans-serif;max-width:56rem;margin:3rem auto;padding:0 1.2rem;color:#252832;background:#fffafb}h1{line-height:1.3}h2{margin-top:2rem}a{color:#853c65}code{overflow-wrap:anywhere}.downloads{border:1px solid #b96089;padding:1rem;border-radius:.5rem}li{margin:.4rem 0}</style>
<h1>SnowPastel Shade Viewer</h1>
<p>Windows x64 / 26.5.0.1 撮影版 / 配布修正版 r2 / 2026-11-29</p>
<p><strong>導入前に、以下の説明と<a href="#privacy">プライバシー方針</a>をお読みください。</strong></p>
<p>This software is not provided or supported by Linden Lab, the makers of Second Life.<br>
このソフトウェアはSecond Lifeの開発元Linden Labによる提供・サポートではありません。SnowPastelによる独立した改変Viewerです。</p>
<h2>サポート</h2>
<p>この試験配布版では個別のカスタマーサポートを提供していません。アカウント・決済・Second Lifeサービスについては<a href="https://support.secondlife.com/">Linden Labの窓口</a>をご利用ください。Linden Labはこの改変Viewerのサポート窓口ではありません。</p>
<h2>含まれる機能と制限</h2>
<p>ワールドへの画面効果、126本の初期プリセット、ReShade詳細での調整、PNG撮影を対象とした版です。装着HUD・Viewer UIは画面効果の後に描画します。</p>
<ul><li>後続の部位追従45本、追従用EXE・DLL、動画用・天候の追加試作は含みません。全体・指定範囲・深度による背景の加工は使えます。</li>
<li>VLC動画再生プラグインは同梱していません。公式Viewerで再生できる一部メディアを再生できない場合があります。</li>
<li>外部の347プリセットは初期同梱していません。Optionalの案内に沿って本人が素材を取得します。原本・FX・画像には各作者の条件が適用されます。</li>
<li>開発PCでの起動・描画・撮影を確認しています。別PC・別GPU、動画録画、タイル撮影、全外部プリセットとの互換性は未確認です。</li></ul>
<h2 id="privacy">プライバシー方針</h2>
<p>対象はこの配布版と付属ランチャーです。最終更新: 2026-11-29。</p>
<ul><li><strong>このPCへの保存:</strong> ランチャーは展開先の<code>UserData</code>に設定、ログ、キャッシュ等を保存します。ユーザー名・記憶を有効にしたログイン情報、チャットログ、接続先やコンピューター情報がローカルファイルに含まれることがあります。プリセット設定は<code>ScreenEffects</code>に、撮影画像や保存先を変更したチャットログ等は利用者が指定した場所に保存します。</li>
<li><strong>Second Lifeへの接続:</strong> 認証・ワールド表示・チャット・ボイス等の利用に必要なデータをLinden Labおよびサービス提供先へ送信します。公式Viewer由来の利用統計、端末・描画性能等の送信経路を含みます。処理は<a href="https://lindenlab.com/privacy">Linden Labのプライバシーポリシー</a>も確認してください。</li>
<li><strong>Web・メディア:</strong> ログイン画面の案内、内蔵ブラウザー、表示するWeb・メディア等の接続先に、IPアドレス等の通常の通信情報が渡ります。各接続先の方針が適用されます。</li>
<li><strong>ReShadeの版確認:</strong> 組込ReShadeは起動時にGitHub APIの<code>api.github.com/repos/crosire/reshade/tags</code>へ版確認のリクエストを行います。IPアドレス等の通信情報がGitHubに渡ります。参照先の<a href="https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement">GitHubのプライバシー方針</a>も確認してください。</li>
<li><strong>SnowPastelによる独自収集:</strong> この版には、SnowPastel独自の収集サーバーへのユーザー情報・チャット・画像の自動送信機能を追加していません。外部への画像投稿・ファイル送信を利用者が選んだ場合は、その送信先へデータが渡ります。</li>
<li><strong>保持と削除:</strong> ローカルデータは利用者が削除するまで残る場合があります。Viewer終了後に必要なファイルを退避し、展開フォルダと、別途指定した保存先を必要に応じて削除してください。ログやUserDataを他人へ渡すと、そこに含まれる個人情報も共有されます。Linden Lab等へ送信済みのデータは各サービスの方針に従います。</li></ul>
<h2>導入・削除とソース</h2>
<p>ZIP全体を短い書き込み可能なフォルダへ展開し、最上位の<code>SnowPastel Shade Viewer.exe</code>を起動してください。旧フォルダへの上書き展開は避けてください。削除はViewerと関連プロセスを終了した後、必要な画像・ログ・設定を退避して展開フォルダを削除します。別のViewerの導入先は変更しません。</p>
<p>対応ソースZIPを本体と同じ場所に提供します。ライセンスは本体ZIPの<code>Licenses</code>、再構成手順はソースZIPの<code>BUILD.txt</code>をご覧ください。r2は入力設定・配布資料・ソース同梱を修正したもので、ViewerとReShadeの実行コードは初版と同じです。</p>
''' + links + '\n</html>\n'


def repair_binary(source, target):
    config_name = 'ScreenEffects/ReShade.ini'
    replacements = {
        'はじめに.md': (ROOT/'tools/distribution/はじめに.md').read_bytes(),
        '配布前にお読みください.html': disclosure_page(False).encode('utf-8'),
    }
    with zipfile.ZipFile(source) as original:
        names = original.namelist()
        if len(names) != len(set(names)) or original.testzip():
            raise ValueError('Invalid binary archive')
        for name in names:
            path = PurePosixPath(name)
            if path.is_absolute() or '..' in path.parts or path.parts[0] != ORIGINAL:
                raise ValueError('Unexpected archive path: '+name)
            if 'UserData' in path.parts:
                raise ValueError('Personal data in original archive')
        body = original.read(ORIGINAL+'/'+config_name).decode('utf-8-sig')
        config = configparser.RawConfigParser()
        config.optionxform = str
        config.read_string(body)
        if not config.has_section('INPUT'):
            config.add_section('INPUT')
        config.set('INPUT', 'InputProcessing', '1')
        import io
        buffer = io.StringIO()
        config.write(buffer, space_around_delimiters=False)
        replacements[config_name] = buffer.getvalue().encode('utf-8')
        partial = target.with_suffix('.partial')
        with zipfile.ZipFile(partial, 'w', zipfile.ZIP_DEFLATED, compresslevel=4) as repaired:
            for info in original.infolist():
                relative = info.filename[len(ORIGINAL)+1:]
                if relative not in replacements:
                    renamed = copy.copy(info)
                    renamed.filename = DISTNAME+'/'+relative
                    repaired.writestr(renamed, original.read(info))
            for relative, data in sorted(replacements.items()):
                repaired.writestr(DISTNAME+'/'+relative, data)
    with zipfile.ZipFile(partial) as repaired, zipfile.ZipFile(source) as original:
        if repaired.testzip():
            raise ValueError('CRC failure')
        relative_names = [n[len(DISTNAME)+1:] for n in repaired.namelist()]
        presets = [n for n in relative_names if n.startswith('ScreenEffects/library/presets/') and n.endswith('.ini')]
        if len(presets) != 126:
            raise ValueError('Expected the sealed 126-preset release')
        # All original application code, presets, licenses and assets stay byte-identical.
        for name in original.namelist():
            relative = name[len(ORIGINAL)+1:]
            if relative not in replacements:
                if original.read(name) != repaired.read(DISTNAME+'/'+relative):
                    raise ValueError('Unexpected content change: '+relative)
    partial.replace(target)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--original-folder', type=Path, default=OUT)
    parser.add_argument('--output-folder', type=Path, default=OUT/'r2')
    args = parser.parse_args()
    original = args.original_folder.resolve()
    output = args.output_folder.resolve()
    output.mkdir(parents=True, exist_ok=True)
    binary = original/(ORIGINAL+'.zip')
    sources = original/(ORIGINAL+'-sources.zip')
    if digest(binary) != EXPECTED_BINARY or digest(sources) != EXPECTED_SOURCE:
        raise ValueError('Original release changed; review before repackaging')
    fixed_binary = output/(DISTNAME+'.zip')
    fixed_sources = output/(DISTNAME+'-sources.zip')
    repair_binary(binary, fixed_binary)
    repair_from_archive(sources, fixed_sources)
    (output/'配布前にお読みください.html').write_text(disclosure_page(True), encoding='utf-8')
    sums = ''.join(digest(p)+'  '+p.name+'\n' for p in (fixed_binary, fixed_sources))
    (output/'SHA256SUMS.txt').write_text(sums, encoding='ascii')
    report = {
        'revision': 'r2', 'date_jst': '2026-11-29', 'presets': 126,
        'viewer_and_runtime_code_unchanged': True, 'input_processing': 1,
        'source_examples_restored': True,
        'download_disclosures': '配布前にお読みください.html',
        'files': {p.name: {'sha256': digest(p), 'bytes': p.stat().st_size}
                  for p in (fixed_binary, fixed_sources)},
    }
    (output/'packaging-verification.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()

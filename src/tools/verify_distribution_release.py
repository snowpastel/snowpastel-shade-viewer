"""Verify final release archives against their sealed, tested baseline."""
import argparse
import configparser
import hashlib
from html.parser import HTMLParser
import json
from pathlib import Path
import re
import zipfile

from build_viewer_distribution import DISTNAME, OUT
from repair_viewer_distribution import ORIGINAL, EXPECTED_BINARY, EXPECTED_SOURCE
from package_viewer_sources import SAMPLE_SOURCES


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


class Links(HTMLParser):
    def __init__(self):
        super().__init__()
        self.hrefs = []
        self.ids = set()

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == 'a' and 'href' in attrs:
            self.hrefs.append(attrs['href'])
        if 'id' in attrs:
            self.ids.add(attrs['id'])


def verify(folder, baseline):
    binary = folder/(DISTNAME+'.zip')
    sources = folder/(DISTNAME+'-sources.zip')
    old_binary = baseline/(ORIGINAL+'.zip')
    old_sources = baseline/(ORIGINAL+'-sources.zip')
    assert digest(old_binary) == EXPECTED_BINARY
    assert digest(old_sources) == EXPECTED_SOURCE
    report = {'revision': 'r2', 'date_jst': '2026-11-29'}
    changed = []
    with zipfile.ZipFile(binary) as new, zipfile.ZipFile(old_binary) as old:
        assert new.testzip() is None
        names = new.namelist()
        assert len(names) == len(set(names))
        assert not any('/UserData/' in n for n in names)
        for name in old.namelist():
            relative = name[len(ORIGINAL)+1:]
            if old.read(name) != new.read(DISTNAME+'/'+relative):
                changed.append(relative)
        assert sorted(changed) == ['ScreenEffects/ReShade.ini', 'はじめに.md']
        added = set(n[len(DISTNAME)+1:] for n in names) - set(n[len(ORIGINAL)+1:] for n in old.namelist())
        assert added == {'配布前にお読みください.html'}
        presets = [n for n in names if '/ScreenEffects/library/presets/' in n and n.endswith('.ini')]
        assert len(presets) == 126
        config = configparser.RawConfigParser()
        config.read_string(new.read(DISTNAME+'/ScreenEffects/ReShade.ini').decode('utf-8-sig'))
        assert config.getint('INPUT', 'InputProcessing') == 1
        report.update(binary_crc='OK', presets=126, input_processing=1,
                      modified_binary_archive_files=changed,
                      added_binary_archive_files=sorted(added),
                      all_original_executables_dlls_presets_assets_unchanged=True)
    with zipfile.ZipFile(sources) as new, zipfile.ZipFile(old_sources) as old:
        assert new.testzip() is None
        names = set(new.namelist())
        assert len(names) == len(new.namelist())
        original_core = [n for n in old.namelist() if n.startswith(('viewer/','experiments/','reshade-full/','effects/'))]
        assert all(new.read(n) == old.read(n) for n in original_core)
        cmake = new.read('reshade-full/CMakeLists.txt').decode('utf-8-sig')
        paths = set(re.findall(r'(?m)^\s+((?:examples|res|source|include)/[^\s()]+)', cmake))
        missing = sorted(p for p in paths if 'reshade-full/'+p not in names)
        assert not missing, missing
        assert 'tools/distribution/Build-FromSource.ps1' in names
        for required, staged in SAMPLE_SOURCES.items():
            assert new.read(required) == old.read(staged)
        report.update(source_crc='OK', unchanged_original_core_source_files=len(original_core),
                      missing_reshade_cmake_sources=missing,
                      restored_sources=sorted([n for n in names if n.startswith('reshade-full/examples/')]+list(SAMPLE_SOURCES)))
    page = (folder/'配布前にお読みください.html').read_text(encoding='utf-8')
    for required in ('プライバシー', 'サポート', 'not provided or supported by Linden Lab',
                     '126', '45', '347', 'GitHub', 'UserData'):
        assert required in page, required
    links = Links()
    links.feed(page)
    for href in links.hrefs:
        if href.startswith('#'):
            assert href[1:] in links.ids, href
        elif not href.startswith('https://'):
            assert (folder/href).is_file(), href
    report['disclosure_local_links'] = 'OK'
    report['files'] = {p.name: {'sha256': digest(p), 'bytes': p.stat().st_size} for p in (binary, sources)}
    (folder/'SHA256SUMS.txt').write_text(''.join(r['sha256']+'  '+n+'\n' for n,r in report['files'].items()), encoding='ascii')
    (folder/'packaging-verification.json').write_text(json.dumps(report, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--folder', type=Path, default=OUT/'r2')
    parser.add_argument('--baseline', type=Path, default=OUT)
    args = parser.parse_args()
    verify(args.folder.resolve(), args.baseline.resolve())

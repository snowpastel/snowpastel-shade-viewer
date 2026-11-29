"""Stage only reviewed files, with a per-preset offline acquisition catalog."""
import argparse
from html import escape
import hashlib
import json
from pathlib import Path
import re
import shutil

from audit_bundled_presets import OUT, ROOT, NATIVE, LIB, ART, LOCK, digest, read, save, GP, GSP, tree
from build_viewer_distribution import copy

DOWNLOAD = 'https://gshade.org/en/download'
THIRD = ROOT/'effects/third_party'
MAC = THIRD/'maclauncher/Daltonize.fx'
MAC_URL = 'https://github.com/procrastinine/maclauncher/blob/a8709e5a3208b5958772c72793bcf0900e7b9eda/src/modules/shared/reshade/shader-collection/accessibility/daltonize.fx'
MIT = set('ASCII Border CAS Cartoon ChromaticAberration ColorMatrix Curves Dither FakeHDR FilmGrain Levels LiftGammaGain LumaSharpen Monochrome Nostalgia SCurve Sepia Swirl Technicolor2 Tonemap Vibrance Vignette fastBlur AdaptiveFog Deband'.split())
BSD = set('AdaptiveSharpen ColorIsolation ColorfulPoster Colourfulness Comic MultiTonePoster SmartDeNoise CinematicDOF RetroTint'.split())
CC0 = {'BilateralComic','Oilify','Halftone','ReShade'}
TERMS = {'自作INI','作者のPermissions','CC0-1.0','MIT','配布目録のMIT表記'}
def tokens(body):
    return re.sub(r'\s+','',re.sub(r'/\*.*?\*/|//[^\n]*','',body,flags=re.S))
def clearance(p):
    name = p.stem
    if p.suffix.lower() not in {'.fx','.fxh'}:return None
    body = read(p)
    if name=='Daltonize' and p.parent.name=='ReShade':return MAC,'MIT',MAC_URL
    if name=='RetroTint':
        alt=THIRD/'gshade/color-pack/RetroTint.fx'
        if tokens(body)==tokens(read(alt)):p,body=alt,read(alt)
    if name in MIT and 'Permission is hereby granted' in body:return p,'MIT',''
    if name in BSD and 'Redistribution and use' in body:return p,'BSD（ファイル冒頭の条件）',''
    if name in CC0 and ('CC0' in body):return p,'CC0-1.0',''
    if name=='Chromakey' and 'Attribution-ShareAlike 4.0' in body:return p,'CC BY-SA 4.0 · Jakub Maksymilian Fober · 原本',''
    if name=='KeepUI' and 'unencumbered' in body:return p,'Unlicense',''
    if name=='CRT_Lottes' and ('UNLICENSE' in body or 'original license in CRT_Lottes.fxh' in body):return p,'Unlicense（CRT_Lottes.fxh）',''
    if name=='ViewerDepthProbe':return p,'SnowPastel',''
    return None

def asset_sources(name,urls):
    urls=[u.split('  ')[0] for u in urls if not u.startswith('SnowPastel')]
    if name.startswith('qUINT_'):urls.insert(0,'https://github.com/martymcmodding/qUINT')
    if name.startswith('MartysMods'):urls.insert(0,'https://github.com/martymcmodding/iMMERSE')
    urls=[DOWNLOAD if u.startswith('https://gshade.org/download') or '/Mortalitas/GShade/tree/' in u else u for u in urls]
    return list(dict.fromkeys(urls))
def render(catalog):
    def link(url):
        return '<a href="'+escape(url,quote=True)+'">'+escape(url)+'</a>' if url.startswith('https://') else escape(url)
    def row(r):
        state='初期同梱' if r['status']=='bundled' else '個別導入'
        lines=[]
        for path in r['assets']:
            asset=catalog['assets'][path]
            lines.append('<li><code>'+escape(path)+'</code>　'+escape(asset['terms'])+'　'+' ／ '.join(map(link,asset['source']))+'</li>')
        return '<details><summary>'+state+'　'+escape(r['path'])+'</summary><p>プリセット配置先　'+escape(r['install_path'])+'</p><p>'+escape(r['preset_terms'])+'　'+link(r['source'])+'</p><p>'+escape('、'.join(r['unresolved']))+'</p><ul>'+''.join(lines)+'</ul></details>'
    return ('<!doctype html><html lang="ja"><meta charset="utf-8"><title>画面効果423本の同梱と導入</title>'
      '<style>body{max-width:76rem;margin:2rem auto;padding:0 1rem;font-family:system-ui;line-height:1.6;color:#202932}'
      'summary{cursor:pointer;padding:.35rem}details{border-bottom:1px solid #b9c5cd}li{overflow-wrap:anywhere} input{width:22em;max-width:80vw}</style>'
      '<h1>画面効果423本の同梱と導入</h1><p>作者やファイル名で検索し、行を開くと必要なFX、共通ヘッダー、LUTと取得先を確認できます。'
      '配置先は ScreenEffects を基準としたパスです。「個別に用意」のリンクは入手候補です。取得した版はインポート時にSHA-256で照合します。</p>'
      '<label>検索 <input id="q" type="search"></label>'+''.join(row(r) for r in catalog['presets'])+
      '<script>q.oninput=()=>document.querySelectorAll("details").forEach(d=>d.hidden=!d.textContent.toLowerCase().includes(q.value.toLowerCase()))</script></html>')

def stage(bundle):
    data=json.loads((OUT/'audit.json').read_bytes())
    listing=json.loads((ART/'photo-presets/gposingway-tree.json').read_bytes())
    by_blob={row['sha']:row['path'] for row in listing['tree'] if row['type']=='blob'}
    supplements={r['sha256']:r['source'] for r in json.loads((ART/'gshade-standard/supplement.json').read_bytes())}
    approved={}
    effects=bundle/'ScreenEffects'
    optional=bundle/'Optional'
    if (effects/'library/presets/初期プリセット').exists() or (optional/'Presets/SnowPastel_撮影用').exists():
        raise ValueError('Use a fresh staging directory for the new preset layout')
    for rel,a in data['assets'].items():
        p=NATIVE/rel
        assert digest(p)==a['sha256'], rel
        a['source']=asset_sources(p.name,a['source'])
        raw=p.read_bytes()
        blob=hashlib.sha1(b'blob '+str(len(raw)).encode()+b'\0'+raw).hexdigest()
        if blob in by_blob:a['source'].insert(0,tree(GP.replace('/tree/','/blob/'),by_blob[blob]))
        if a['sha256'] in supplements:a['source'].insert(0,supplements[a['sha256']])
        a['source']=list(dict.fromkeys(a['source']))
        approval=clearance(p)
        if approval:
            file,terms,url=approval
            a['terms']=terms
            if url:a['replacement_source']=url
            approved[rel]=file
        else:a['terms']='個別に用意（本製品での再配布許諾を確認できず）'
    protected={s.strip()[2:] for s in read(OUT/'GShade-preset-terms.md').splitlines() if s.startswith('  * ')}
    used=set()
    for r in data['presets']:
        name=r['path']; group=name.split('/')[0]
        if group in protected or group.startswith('Neneko ColorS'):
            r['preset_terms']='GShade配布限定。別製品への同梱は作者の許可が必要'
        if group=='GShade標準' and 'ipsuShade/' in name:r['source']=tree(GSP,name.split('/',1)[1])
        if group=='ipsuShade':
            ref=LOCK['ipsushade-reference']
            r['source']=tree(ref['url'].removesuffix('.git')+'/blob/'+ref['commit'],'reshade-presets/'+name)
        r['source']=r['source'].replace('GShade-Presets/-/tree/','GShade-Presets/-/blob/')
        r['distributed']=r['preset_terms']!='自作INI'
        if r['distributed']:
            dest=name
        else:
            category={'SnowPastel_撮影用':'撮影用','初期プリセット':'初期のFX'}.get(group,group)
            dest='SnowPastel/'+category+'/'+name.split('/',1)[1]
        r['install_path']=dest
        missing=[p for p in r['assets'] if p not in approved]
        r['status']='bundled' if not missing and not r['unresolved'] and r['preset_terms'] in TERMS else 'external'
        src=LIB/'presets'/name
        assert digest(src)==r['sha256']
        if r['status']=='bundled':
            used.update(r['assets']);copy(src,effects/'library/presets'/dest)
            if r['distributed']:(effects/'library/presets'/group/'.distributed-source').touch()
        elif not r['distributed']:copy(src,optional/'Presets'/dest)
    # The original oil-paint preset uses the existing CC0 Oilify file.
    oil=next(k for k in approved if k.endswith('/Oilify.fx'))
    used.add(oil);used.add('effects/ReShade.fxh')
    locked=json.loads((ROOT/'tools/distribution/approved-assets.json').read_bytes())
    if set(locked)!=used:raise ValueError('Review added or removed dependencies before packaging')
    for p in used:
        if locked[p]['installed_sha256']!=data['assets'][p]['sha256'] or locked[p]['bundled_sha256']!=digest(approved[p]):
            raise ValueError('Reviewed file changed: '+p)
        copy(approved[p],effects/p)
        data['assets'][p]['bundled_sha256']=digest(approved[p])
    for name,a in data['assets'].items():
        if name not in used and name in approved:a['terms']='個別に用意（'+a['terms']+'、初期同梱では未使用）'
    for path in (ROOT/'effects').glob('SnowPastel*.fx'):copy(path,effects/'effects'/path.name)
    copy(ROOT/'effects/textures/SnowPastelFrostVeins.png',effects/'textures/SnowPastelFrostVeins.png')
    shutil.copytree(ROOT/'effects/presets',effects/'library/presets/SnowPastel',dirs_exist_ok=True)
    for folder in ['effects','textures','library/textures','library/required-shaders','cache']:(effects/folder).mkdir(parents=True,exist_ok=True)
    (effects/'ReShade.ini').write_text('[GENERAL]\nEffectSearchPaths=.\\effects,.\\library\\required-shaders\\**\nTextureSearchPaths=.\\textures,.\\library\\textures\\**\nIntermediateCachePath=.\\cache\nPresetPath=.\\library\\presets\\SnowPastel\\写真アプリ風\\暖色フィルム.ini\nSkipLoadingDisabledEffects=1\nPresetTransitionDuration=0\nPreprocessorDefinitions=RESHADE_DEPTH_INPUT_IS_REVERSED=0,RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN=0,RESHADE_DEPTH_INPUT_IS_LOGARITHMIC=0,RESHADE_DEPTH_LINEARIZATION_FAR_PLANE=1000.0\n[INPUT]\nInputProcessing=1\n[OVERLAY]\nTutorialProgress=4\nAutoSavePreset=0\n',encoding='utf-8')
    copy(THIRD/'maclauncher/LICENSE',bundle/'Licenses/MacLauncher-MIT.txt')
    copy(ART/'viewer-fx-explorer/downloads/AquitaineStudio/LICENSE',bundle/'Licenses/AquitaineStudio-CC0.txt')
    copy(ROOT/'tools/distribution/Import-ScreenEffects.ps1',optional/'Import-ScreenEffects.ps1')
    copy(ROOT/'tools/distribution/はじめに.md',bundle/'はじめに.md')
    save(optional/'catalog.json',data)
    (optional/'画面効果の同梱と個別導入.html').write_text(render(data),encoding='utf-8')
    print('Previous pool',sum(r['status']=='bundled' for r in data['presets']),'/',len(data['presets']),'new',len(list((ROOT/'effects/presets').rglob('*.ini'))),'assets',len(used))

if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('folder',type=Path)
    stage(parser.parse_args().folder.resolve())


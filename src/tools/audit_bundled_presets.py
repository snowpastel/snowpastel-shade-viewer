"""Trace the installed library with the pinned ReShade preprocessor, for packaging."""
from collections import defaultdict
from functools import lru_cache
from pathlib import Path
from urllib.parse import quote
import configparser
import hashlib
import json
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / 'artifacts'
OUT = ART / 'distribution'
NATIVE = Path('C:/SPSFX/explr/native')
LIB = NATIVE / 'library'
FXROOTS = [NATIVE/'effects', LIB/'required-shaders']
TEXROOTS = [NATIVE/'textures', LIB/'textures']
GS = 'https://github.com/Mortalitas/GShade'
GSP = 'https://gitlab.com/Mortalitas/GShade-Presets/-/tree/501b59ea1dc17b296c1643bd09ca18bceeff6bf8/FFXIV/'
GP = 'https://github.com/gposingway/gposingway/tree/734dfd7b5fe825d72c90c04dbf77de78dba8b552'
LOCK = {x['name']:x for x in json.loads((ROOT/'sources.lock.json').read_bytes())['sources']}
DEFAULTS = dict(RESHADE_DEPTH_INPUT_IS_REVERSED='0', RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN='0',
                RESHADE_DEPTH_INPUT_IS_LOGARITHMIC='0', RESHADE_DEPTH_LINEARIZATION_FAR_PLANE='1000.0')

def read(path):
    return path.read_text(encoding='utf-8-sig',errors='replace')

@lru_cache(None)
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def save(path,data):
    path.parent.mkdir(exist_ok=True,parents=True)
    path.write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')

def tree(repo,relative):
    return repo.removesuffix('/')+'/'+quote(relative.replace('\\','/'),safe='/')

def indexed(dirs):
    result=defaultdict(list)
    for root in dirs:
        for path in sorted(root.rglob('*')):
            if path.is_file():
                result[path.name.lower()].append(path)
    return result

def upstream_index():
    urls=defaultdict(list)
    def add(path,repo,relative,h=None):
        if path.suffix.lower() in {'.fx','.fxh','.ini','.png','.dds','.jpg','.jpeg','.bmp','.h'}:
            urls[h or digest(path)].append(tree(repo,relative))
    for key in ('gshade-reference','reshade-shaders-slim','quint','ipsushade-reference'):
        root=ROOT.parent/key
        spec=LOCK[key]
        url=spec['url'].removesuffix('.git')+'/blob/'+spec['commit']
        entries=subprocess.check_output(['git','-C',str(root),'ls-tree','-rz','HEAD'])
        for entry in entries.split(b'\0'):
            if not entry:continue
            meta,raw=entry.split(b'\t',1)
            relative=raw.decode('utf-8')
            urls[meta.split()[-1].decode()].append(tree(url,relative))
    for file in ('viewer-fx-explorer/downloads/manifest.json','photo-presets/downloads/manifest.json',
                 'photo-presets/wifi-provenance.json','photo-presets/cinematic-provenance.json'):
        rows=json.loads((ART/file).read_bytes())
        for pack in (rows if isinstance(rows,list) else [rows]):
            url=(pack.get('repo') or pack['repository'])+'/blob/'+pack['commit']
            for f in pack['files']:
                name=f.get('repository_path') or f['path']
                add(Path(name),url,name,f['sha256'])
    for area in ('gshade-standard','gshade-standard-remaining','wifi-navigation'):
        f=ART/area/('wifi-installed.json' if area=='wifi-navigation' else 'inputs.json')
        for x in json.loads(f.read_bytes())['dependencies']:
            src=x.get('source','').replace('\\','/')
            if '/standard-public/' in src:
                urls[x['sha256']].append(tree(GS+'/tree/'+LOCK['gshade-reference']['commit'],src.split('/standard-public/')[-1]))
            elif '/gshade-shaders/' in src:
                urls[x['sha256']].append('https://gshade.org/download/  gshade-shaders/'+src.split('/gshade-shaders/')[-1])
    for x in json.loads((ART/'gshade-standard-remaining/supplement.json').read_bytes()):
        urls[x['sha256']].append(tree(GP,x['path']))
    def lookup(path):
        data=path.read_bytes()
        blob=hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()
        return urls.get(digest(path),[])+urls.get(blob,[])
    return lookup

def read_preset(p):
    config=configparser.RawConfigParser(strict=False,interpolation=None,inline_comment_prefixes=None)
    config.optionxform=str
    config.read_string('[root]\n'+read(p))
    return config

def macros(value):
    result={}
    for item in value.replace(',,','\x01').split(','):
        key,sep,value=item.partition('=')
        if sep and re.fullmatch(r'\w+',key.strip()):
            result[key.strip()]=value.replace('\x01',',').strip()
    return result

def main():
    OUT.mkdir(exist_ok=True,parents=True)
    sources=upstream_index()
    files=indexed(FXROOTS)
    images=indexed(TEXROOTS)
    include_dirs=list(dict.fromkeys([*FXROOTS]+[p.parent for group in files.values() for p in group]))
    tool=ART/'compat-survey/build/Release/shadefxinspect.exe'
    metadata=OUT/'preprocessor'
    metadata.mkdir(exist_ok=True)
    short=defaultdict(set)
    for name,paths in files.items():
        if name.endswith('.fx'):
            for tech in re.findall(r'\btechnique(?:11)?\s+(\w+)',read(paths[0])):
                short[tech].add(paths[0].name)
    # Use the runtime's actual resolved order for old unqualified technique names.
    resolved={}
    for trial in ['gshade-standard','gshade-standard-remaining']:
        records=json.loads((ART/trial/'selection.json').read_bytes())['cases']
        for row in records:
            proof=row.get('evidence') or ''
            file=Path(proof) if isinstance(proof,str) else Path()
            if not file.is_file():
                file=ART/trial/'gpu'/str(row.get('index',''))/'result.json'
            if file.is_file():
                result=json.loads(file.read_bytes())
                resolved[result.get('sha256')]=result.get('enabled',[])
    assets={}
    @lru_cache(None)
    def macro_names(fx):
        seen=set()
        words=set()
        def visit(path):
            if path in seen:return
            seen.add(path)
            body=read(path)
            words.update(re.findall(r'\b\w+\b',body))
            for name in re.findall(r'^\s*#\s*include\s*["<]([^">]+)[">]',body,re.M):
                local=path.parent/name
                if local.is_file():visit(local)
                else:
                    for inc in files.get(Path(name).name.lower(),[]):visit(inc)
        visit(fx)
        return words
    def asset(path):
        rel=path.relative_to(NATIVE).as_posix()
        if rel not in assets:
            h=digest(path)
            where=sources(path)
            if not where:
                if 'MartysMods' in path.as_posix() or path.name.startswith('MartysMods_'):
                    where=['https://github.com/martymcmodding/iMMERSE']
                elif path.name=='ViewerDepthProbe.fx':
                    where=['SnowPastel / experiments']
                else:
                    where=[GP,'https://gshade.org/download/']
            assets[rel]={'sha256':h,'source':list(dict.fromkeys(where))}
        return rel
    @lru_cache(None)
    def inspect(path,definitions):
        key=hashlib.sha256((digest(path)+str(definitions)).encode()).hexdigest()
        dest=metadata/(key+'.json')
        if not dest.exists():
            # The inspector accepts a narrow Windows argv; use an ASCII temporary output name.
            with tempfile.TemporaryDirectory() as tmp:
                tmpout=Path(tmp)/'out.json'
                subprocess.run([str(tool),str(path),str(tmpout),str(path.parent),*map(str,include_dirs),
                                *[k+'='+v for k,v in definitions]],capture_output=True)
                if not tmpout.exists(): return None
                data=json.loads(tmpout.read_text(encoding='utf-8',errors='replace'))
                save(dest,data)
        return json.loads(dest.read_bytes())
    catalog=[]
    for p in sorted((LIB/'presets').rglob('*.ini')):
        name=p.relative_to(LIB/'presets').as_posix()
        group=name.split('/')[0]
        conf=read_preset(p)
        techniques=[t.strip() for t in conf.get('root','Techniques',fallback='').split(',') if t.strip()]
        deps=set()
        missing=set()
        for tech in techniques:
            base,_,fn=tech.partition('@')
            if not fn:
                possible={t.partition('@')[2] for t in resolved.get(digest(p),[]) if t.partition('@')[0]==base}
                if not possible: possible=short[base]
                if len(possible)==1: fn=next(iter(possible))
            choices=files.get(fn.lower())
            if not choices:
                missing.add('FX: '+(fn or tech))
                continue
            fx=choices[0]
            deps.add(asset(fx))
            defs={**DEFAULTS,**macros(conf.get('root','PreprocessorDefinitions',fallback='')),
                  **macros(conf.get(fn,'PreprocessorDefinitions',fallback=''))}
            info=inspect(fx,tuple(sorted((k,v) for k,v in defs.items() if k in macro_names(fx))))
            if not info or not info['preprocessed'] or not info['parsed']:
                missing.add('解析要確認: '+fn)
            for include in (info or {}).get('includes',[]):
                hdr=Path(include)
                if hdr.is_file() and hdr.is_relative_to(NATIVE):deps.add(asset(hdr))
            for tex in (info or {}).get('textures',[]):
                src=tex['source']
                if not src:continue
                paths=images.get(Path(src).name.lower(),[])
                if paths:
                    deps.add(asset(paths[0]))
                else:missing.add('画像: '+src)
        # Record explicit per-preset image overrides even when a particular FX fails parsing.
        if any('解析要確認' in x for x in missing):
            for source in re.findall(r'["\x27]([^"\x27\r\n,=]+\.(?:png|dds|jpg|jpeg|bmp))["\x27]',read(p),re.I):
                paths=images.get(Path(source).name.lower(),[])
                if paths:deps.add(asset(paths[0]))
        if group in ('SnowPastel_撮影用','初期プリセット','特殊効果'):
            origin='SnowPastel';perm='自作INI'
        elif group=='ipsuShade' or group=='GShade標準':
            origin=(sources(p) or [tree(GSP,name.removeprefix('GShade標準/'))])[0]
            perm='新規プロジェクト同梱はipsusuへ連絡'
        else:
            origin=(sources(p) or [tree(GSP,name)])[0]
            perm={'Witch':'作者のPermissions','WiFi':'配布目録のMIT表記','AquitaineStudio':'CC0-1.0','Okami':'MIT'}.get(group,'作者による本製品向け再配布許諾を確認できず')
            # Identical author originals may also occur in the GShade mirror.
            if group=='Witch Presets' and any('/WitchsPresetsReshade/' in u for u in sources(p)):
                perm='作者のPermissions'
        catalog.append(dict(path=name,sha256=digest(p),source=origin,preset_terms=perm,techniques=techniques,
                            assets=sorted(deps),unresolved=sorted(missing)))
    assert len(catalog)==423
    save(OUT/'audit.json',dict(presets=catalog,assets=assets))
    print('Presets',len(catalog),'distinct dependencies',len(assets),'preprocessor runs',inspect.cache_info())
if __name__=='__main__':
    main()

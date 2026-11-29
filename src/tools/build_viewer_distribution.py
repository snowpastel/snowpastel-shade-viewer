"""Assemble the portable Windows Viewer from tested binaries and curated preset data."""
import argparse
import ctypes
import hashlib
import json
import re
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import zipfile
from xml.etree import ElementTree as ET

from audit_bundled_presets import ROOT, ART, OUT, save

BASE = Path('C:/SPSFX/v')
BUILD = BASE/'build-vc170-64'
EXE = BUILD/'newview-shade-viewer/Release'
APP = Path('C:/SPSFX/explr/app')
DISTNAME = 'SnowPastel-Shade-Viewer-26.5.0.1-win64-r2'

def copy(src,dest):
    dest.parent.mkdir(exist_ok=True,parents=True)
    shutil.copy2(src,dest)

def mark(size):
    from PIL import Image, ImageDraw
    import math
    scale=4
    im=Image.new('RGBA',(size*scale,size*scale))
    draw=ImageDraw.Draw(im)
    width=size*scale
    draw.rounded_rectangle((0,0,width-1,width-1),radius=width*.22,fill='#bd6088')
    center=width/2
    def point(angle,length):
        return (center+width*length*math.cos(angle),center+width*length*math.sin(angle))
    for k in range(6):
        angle=k*math.pi/3-math.pi/2
        draw.line(((center,center),point(angle,.38)),fill='#ffffff',width=max(3,round(width*.052)))
        for side in (-1,1):
            x,y=point(angle,.215)
            x2=x+width*.125*math.cos(angle+side*.85)
            y2=y+width*.125*math.sin(angle+side*.85)
            draw.line(((x,y),(x2,y2)),fill='#fff3f8',width=max(2,round(width*.04)))
    return im.resize((size,size),Image.Resampling.LANCZOS)

def icon_resources(exe, ico):
    # Update only the redistribution copy. Preserve version info, cursors and manifest.
    api=ctypes.WinDLL('kernel32',use_last_error=True)
    P=ctypes.c_void_p
    begin=api.BeginUpdateResourceW;begin.argtypes=[ctypes.c_wchar_p,ctypes.c_int];begin.restype=P
    update=api.UpdateResourceW;update.argtypes=[P,P,P,ctypes.c_ushort,P,ctypes.c_ulong];update.restype=ctypes.c_int
    end=api.EndUpdateResourceW;end.argtypes=[P,ctypes.c_int];end.restype=ctypes.c_int
    load=api.LoadLibraryExW;load.argtypes=[ctypes.c_wchar_p,P,ctypes.c_ulong];load.restype=P
    free=api.FreeLibrary;free.argtypes=[P]
    names_cb=ctypes.WINFUNCTYPE(ctypes.c_int,P,P,P,ctypes.c_ssize_t)
    lang_cb=ctypes.WINFUNCTYPE(ctypes.c_int,P,P,P,ctypes.c_ushort,ctypes.c_ssize_t)
    enum_names=api.EnumResourceNamesW;enum_names.argtypes=[P,P,names_cb,ctypes.c_ssize_t]
    enum_lang=api.EnumResourceLanguagesW;enum_lang.argtypes=[P,P,P,lang_cb,ctypes.c_ssize_t]
    existing=[]
    def name_cb(module,kind,name,dummy):
        cb=lang_cb(lambda m,t,n,lang,x:existing.append((kind,name,lang)) or 1)
        return enum_lang(module,kind,name,cb,0)
    module=load(str(exe),None,2)
    if not module:raise ctypes.WinError(ctypes.get_last_error())
    cb=names_cb(name_cb)
    try:
        for kind in (3,14):enum_names(module,kind,cb,0)
    finally:free(module)
    groups=[(n,lang) for k,n,lang in existing if k==14]
    if not groups:raise ValueError('No application icon resources')
    data=ico.read_bytes()
    count=struct.unpack_from('<H',data,4)[0]
    handle=begin(str(exe),0)
    if not handle:raise ctypes.WinError(ctypes.get_last_error())
    def put(kind,key,lang,payload):
        buf=ctypes.create_string_buffer(payload) if payload else None
        if not update(handle,kind,key,lang,buf,len(payload)):raise ctypes.WinError(ctypes.get_last_error())
    try:
        for k,n,l in existing:put(k,n,l,b'')
        for language in set(l for _,l in groups):
            group=bytearray(data[:6])
            for i in range(count):
                ent=6+16*i
                length,offset=struct.unpack_from('<II',data,ent+8)
                put(3,1000+i,language,data[offset:offset+length])
                group.extend(data[ent:ent+12]+struct.pack('<H',1000+i))
            for n,l in groups:
                if l==language:put(14,n,l,bytes(group))
    except BaseException:
        end(handle,1);raise
    if not end(handle,0):raise ctypes.WinError(ctypes.get_last_error())

def llsd(node):
    if node.tag=='map':
        items=list(node)
        return {key.text:llsd(value) for key,value in zip(items[::2],items[1::2])}
    if node.tag=='array':return [llsd(x) for x in node]
    return node.text

def enable_utf8_process_paths(viewer):
    # Viewer paths are UTF-8, including Boost.Process child working directories.
    mt=next(iter(sorted(Path('C:/Program Files (x86)/Windows Kits/10/bin').glob('*/x64/mt.exe'),reverse=True)))
    setting='<activeCodePage xmlns="http://schemas.microsoft.com/SMI/2019/WindowsSettings">UTF-8</activeCodePage>'
    with tempfile.TemporaryDirectory() as tmp:
        manifest=Path(tmp)/'app.manifest'
        for name in ('SnowPastelShadeViewer.exe','slplugin.exe'):
            exe=viewer/name
            subprocess.run([str(mt),'-nologo','-inputresource:'+str(exe)+';#1','-out:'+str(manifest)],check=True)
            body=manifest.read_text(encoding='utf-8-sig')
            if 'activeCodePage' in body:continue
            match=re.search(r'</(?:\w+:)?windowsSettings>',body)
            if match:body=body[:match.start()]+setting+body[match.start():]
            else:
                tag='<application xmlns="urn:schemas-microsoft-com:asm.v3"><windowsSettings>'+setting+'</windowsSettings></application>'
                body=body.replace('</assembly>',tag+'</assembly>')
            manifest.write_text(body,encoding='utf-8')
            subprocess.run([str(mt),'-nologo','-manifest',str(manifest),'-outputresource:'+str(exe)+';#1'],check=True)

def viewerdir(bundle):
    viewer=bundle/'Viewer'
    if viewer.exists():raise FileExistsError(viewer)
    viewer.mkdir(parents=True)
    for p in EXE.iterdir():
        if p.is_file() and (p.suffix.lower() in {'.dll','.crt','.dae'} or p.name in {'SnowPastelShadeViewer.exe','slplugin.exe','featuretable.txt','licenses.txt','ReShade-FX-LICENSE.txt'}):
            copy(p,viewer/p.name)
    for name in ('app_settings','skins','fonts','character'):
        shutil.copytree(APP/name,viewer/name)
    shutil.copytree(EXE/'app_settings',viewer/'app_settings',dirs_exist_ok=True)
    shutil.copytree(EXE/'llplugin',viewer/'llplugin')
    dll=ART/'viewer-fx-explorer/build-runtime/bin/Release/SnowPastelExplorerV264.dll'
    tested=json.loads((ART/'viewer-fx-explorer/bridge-gpu/result.json').read_bytes())
    if hashlib.sha256(dll.read_bytes()).hexdigest()!=tested['dll_sha256']:raise ValueError('untested DLL')
    copy(dll,viewer/dll.name)
    packages=BUILD/'packages'
    for name in ('dictionaries','lsl_definitions'):
        if (packages/name).is_dir():shutil.copytree(packages/name,viewer/'app_settings'/name,dirs_exist_ok=True)
    licenses=bundle/'Licenses'
    shutil.copytree(packages/'LICENSES',licenses/'Viewer-packages')
    for path in [BASE/'LICENSE',BASE/'doc/LICENSE-source.txt',BASE/'doc/LICENSE-logos.txt',BASE/'doc/contributions.txt',
                 ROOT/'work/reshade-full/LICENSE.md']:
        copy(path,licenses/('ReShade-BSD.txt' if path.name=='LICENSE.md' else path.name))
    for path in (ROOT/'work/reshade-full/deps').rglob('*'):
        if path.is_file() and path.name.upper().startswith(('LICENSE','COPYING','NOTICE')) and '.git' not in path.parts:
            copy(path,licenses/'ReShade-deps'/path.relative_to(ROOT/'work/reshade-full/deps'))
    deps=llsd(ET.parse(packages/'installed-packages.xml').getroot()[0])['dependencies']
    save(licenses/'Viewer-package-sources.json',{k:{f:v for f,v in d.get('package_description',{}).items()
        if f in {'license','license_file','copyright','version','canonical_repo','vcs_url','vcs_revision'}}
        for k,d in deps.items()})
    enable_utf8_process_paths(viewer)
    apply_branding(bundle)
    (licenses/'Changes.txt').write_text('SnowPastel Shade Viewer is an independent modified Second Life Viewer. '
        'Windows title, application icons and skin labels have been changed. World rendering, native depth, capture and preset controls are modified. '
        'Second Life Viewer artwork is credited to Linden Research, Inc.; see LICENSE-logos.txt. '
        'The embedded ReShade runtime is a modified build; see ReShade-BSD.txt.\n',encoding='utf-8')

def apply_branding(bundle):
    from PIL import Image
    viewer=bundle/'Viewer'
    ico=OUT/'snowpastel.ico';mark(256).save(ico,sizes=[(n,n) for n in (16,24,32,48,64,128,256)])
    icon_resources(viewer/'SnowPastelShadeViewer.exe',ico)
    for name in ('SL_Logo.png','startup_logo.png','login_sl_logo.png','login_sl_logo_horizontal.png','login_sl_logo_small.png','sl_logo_rotate_black.gif','hand.png'):
        for p in (viewer/'skins').rglob(name):
            with Image.open(p) as old:w,h=old.size
            surface=Image.new('RGBA',(w,h));symbol=mark(min(w,h))
            surface.paste(symbol,((w-symbol.width)//2,(h-symbol.height)//2))
            surface.save(p)
    launcher=bundle/'SnowPastel Shade Viewer.exe'
    subprocess.run(['C:/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe','/nologo','/target:winexe',
                    '/win32icon:'+str(ico),'/out:'+str(launcher),str(ROOT/'tools/distribution/Launcher.cs')],check=True)
def archive(bundle,target):
    with tempfile.TemporaryDirectory() as tmp:
        local=Path(tmp)/target.name
        write_archive(bundle,local)
        copy(local,target.with_suffix('.partial'))
        target.with_suffix('.partial').replace(target)

def write_archive(bundle,target):
    with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED,compresslevel=4,allowZip64=True) as z:
        for p in sorted(bundle.rglob('*')):
            if p.is_symlink():raise ValueError(p)
            rel=p.relative_to(bundle)
            if rel.parts[:2]==('Viewer','llplugin') and (p.name.lower() in ('libvlc.dll','libvlccore.dll','media_plugin_libvlc.dll') or rel.parts[2:3]==('plugins',)):
                continue
            if p.is_file():z.write(p,DISTNAME+'/'+p.relative_to(bundle).as_posix())

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('step',choices=['viewer','zip'])
    parser.add_argument('folder',type=Path)
    args=parser.parse_args()
    if args.step=='viewer':viewerdir(args.folder.resolve())
    else:archive(args.folder.resolve(),OUT/(DISTNAME+'.zip'))


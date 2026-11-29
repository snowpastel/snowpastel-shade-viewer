"""Archive the Windows Viewer build inputs; exclude profiles, binaries and user archives."""
import argparse
import os
import re
import zipfile
from pathlib import Path
from build_viewer_distribution import BASE, ROOT, OUT, DISTNAME

EXAMPLE_SOURCES = ('examples/09-depth/generic_depth_addon.cpp',
                   'examples/15-effect_runtime_sync/runtime_sync_addon.cpp')
SAMPLE_SOURCES = {
    'experiments/fx-controls/effects/SnowPastelMonochrome.fx':
        'viewer/indra/newview/app_settings/shade_fx/SnowPastelReShadeMonochrome.fx',
    'experiments/fx-unmodified/effects/SnowPastelMonochrome.fx':
        'viewer/indra/newview/app_settings/shade_fx/SnowPastelMonochrome.fx',
}


def repair_from_archive(source, target):
    """Keep the original binary's source snapshot, rather than a later trial tree."""
    replacements = {}
    with zipfile.ZipFile(source) as original:
        for required, staged in SAMPLE_SOURCES.items():
            replacements[required] = original.read(staged)
    for relative in EXAMPLE_SOURCES:
        path = ROOT/'work/reshade-full'/relative
        reference = ROOT.parent/'reshade-6.8.0'/relative
        if path.read_bytes() != reference.read_bytes():
            raise ValueError('Review modified upstream build input: '+relative)
        replacements['reshade-full/'+relative] = path.read_bytes()
    for name in ('package_viewer_sources.py', 'build_viewer_distribution.py',
                 'repair_viewer_distribution.py', 'verify_distribution_release.py', 'stage_distribution_presets.py'):
        replacements['tools/'+name] = (ROOT/'tools'/name).read_bytes()
    for path in (ROOT/'tools/distribution').iterdir():
        if path.is_file():
            replacements['tools/distribution/'+path.name] = path.read_bytes()
    replacements['BUILD.txt'] = BUILD_TEXT.encode('utf-8')
    target.parent.mkdir(parents=True, exist_ok=True)
    partial = target.with_suffix('.partial')
    with zipfile.ZipFile(source) as original, zipfile.ZipFile(
            partial, 'w', zipfile.ZIP_DEFLATED, compresslevel=3) as repaired:
        names = original.namelist()
        if len(names) != len(set(names)) or original.testzip():
            raise ValueError('Invalid source archive')
        for info in original.infolist():
            if info.filename not in replacements:
                repaired.writestr(info, original.read(info))
        for name, body in sorted(replacements.items()):
            repaired.writestr(name, body)
    with zipfile.ZipFile(partial) as repaired:
        names = set(repaired.namelist())
        cmake = repaired.read('reshade-full/CMakeLists.txt').decode('utf-8-sig')
        required = set(re.findall(r'(?m)^\s+((?:examples|res|source|include)/[^\s()]+)', cmake))
        missing = sorted(p for p in required if 'reshade-full/'+p not in names)
        if missing or repaired.testzip():
            raise ValueError('Incomplete source archive: '+repr(missing))
    partial.replace(target)
    return target


BUILD_TEXT = '''SnowPastel Shade Viewer 26.5.0.1 Windows x64, packaging revision r2

The viewer/, experiments/ and reshade-full/ trees preserve the original tested
126-preset release source snapshot. This is not the later tracking trial.
The two ReShade examples and two sample FX files referenced by CMake are included
in r2. The FX are restored from the staged copies in the original source archive. Runtime and
Viewer binary code are unchanged; r2 changes packaging, input config and docs.

Requirements: Windows x64, Visual Studio 2022 C++ Build Tools, Windows SDK,
Git, Python 3.12 with autobuild and the Viewer build dependencies.
Use a very short writable extraction path, e.g. C:\\sv-src. The WebRTC package
contains deeply nested filenames, so an ordinary Downloads path can exceed the
Windows path limit even when this archive itself extracts successfully.
Use a physically short path: autobuild resolves subst drive mappings back to
their original paths, so a drive-letter alias alone does not avoid this limit.
Runtime dependencies and generated glad
loaders are included. Viewer autobuild packages may require network downloads.

Open PowerShell in this extracted source folder:
  .\\tools\\distribution\\Build-FromSource.ps1 -Phase runtime
  .\\tools\\distribution\\Build-FromSource.ps1 -Phase viewer-configure -ToolEnvironment C:\\path\\to\\python-venv
  .\\tools\\distribution\\Build-FromSource.ps1 -Phase viewer-build
  .\\tools\\distribution\\Build-FromSource.ps1 -Phase viewer-test

The runtime is built under build-runtime/bin/Release. The Viewer is built under
viewer/build-vc170-64/newview-shade-viewer/Release. The helper resolves paths
relative to this archive, not the developer's C:/SPSFX tree.
The older build_first_pass.ps1 records the original developer machine setup.

Packaging: repair_viewer_distribution.py creates r2 from the original release
archives so it cannot accidentally bundle later trial shaders or personal data.
Launcher.cs and build_viewer_distribution.py preserve launcher/icon sources.
Licenses are included in the binary archive; ReShade is a modified BSD build.
Viewer artwork: see viewer/doc/LICENSE-logos.txt.
'''

def main():
    target=OUT/(DISTNAME+'-sources.zip')
    skip={'.git','.vs','__pycache__','build-vc170-64'}
    with zipfile.ZipFile(target.with_suffix('.partial'),'w',zipfile.ZIP_DEFLATED,compresslevel=3) as z:
        def tree(src,prefix,keep=lambda _:True):
            for current,dirs,files in os.walk(src):
                dirs[:]=[d for d in dirs if d not in skip and not (Path(current)/d).is_symlink()]
                for filename in sorted(files):
                    path=Path(current)/filename
                    if filename in skip or path.is_symlink() or not keep(path):continue
                    z.write(path,prefix+'/'+path.relative_to(src).as_posix())
        tree(BASE,'viewer')
        for name in ('viewer-fx-explorer','reshade-full','fx-controls','fx-unmodified'):
            tree(ROOT/'experiments'/name,'experiments/'+name,
                 lambda p:p.suffix.lower() in ('.cpp','.c','.hpp','.h','.cmake','.xml','.fx','.fxh') or p.name=='CMakeLists.txt')
        for name in ('source','include','res','deps','examples'):
            tree(ROOT/'work/reshade-full'/name,'reshade-full/'+name,
                 lambda p:not any(x in p.parts for x in ('__pycache__','.github')) and p.suffix.lower() not in
                 ('.pyc','.obj','.exe','.dll','.lib','.pdb','.exp','.a','.so','.zip','.jar'))
        for name in ('CMakeLists.txt','LICENSE.md','.gitmodules','README.md'):
            z.write(ROOT/'work/reshade-full'/name,'reshade-full/'+name)
        z.write(ROOT/'patches/0021-viewer-product-name.patch','patches/0021-viewer-product-name.patch')
        for name in ('build_first_pass.ps1','build_screen_effects_viewer.ps1','build_viewer_distribution.py',
                     'audit_bundled_presets.py','package_viewer_sources.py','stage_distribution_presets.py','stage_viewer_product_ui.py'):
            z.write(ROOT/'tools'/name,'tools/'+name)
        z.write(ROOT/'sources.lock.json','sources.lock.json')
        z.write(ROOT/'sources/build-variables/variables','sources/build-variables/variables')
        z.write(ROOT/'sources/master-message-template/message_template.msg','sources/master-message-template/message_template.msg')
        tree(ROOT/'tools/distribution','tools/distribution')
        for name in ('openal-sources.zip','hunspell-sources.zip','openal-upstream.zip','hunspell-upstream.zip'):
            z.write(OUT/name,'third-party/'+name)
        tree(ROOT/'effects','effects')
        z.writestr('BUILD.txt', BUILD_TEXT)
    target.with_suffix('.partial').replace(target)
    print(target,target.stat().st_size)
if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--base-archive', type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.base_archive:
        print(repair_from_archive(args.base_archive.resolve(),
              (args.output or OUT/(DISTNAME+'-sources.zip')).resolve()))
    elif args.output:
        parser.error('--output requires --base-archive')
    else:
        main()

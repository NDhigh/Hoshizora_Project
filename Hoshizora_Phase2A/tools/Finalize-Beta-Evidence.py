"""Beta 10 evidence only: --snapshot-source before final build; default package after reports.
Does not build, install, execute runtime, access hardware or change any service.
"""
from __future__ import annotations
import argparse
import ctypes
from ctypes import wintypes
import datetime
import difflib
import hashlib
import json
from pathlib import Path
import re
import zipfile
import struct
from screenshot_evidence import EvidenceError, atomic_json, normalize_and_index, verify_index

BETA = Path(__file__).resolve().parents[1]
REPORT = BETA/'report'
VERSION = '0.2.0-beta.10'
INPUT_FOLDERS = ('src','tests','tools','assets','installer')
RUNTIME_NAMES = ('Hoshizora.exe','HoshizoraService.exe','HoshizoraSession.exe','HoshizoraSetup-x64.exe','Uninstall.exe')
PAYLOAD_NAMES = {'Hoshizora.exe','HoshizoraService.exe','HoshizoraSession.exe','Uninstall.exe','THIRD_PARTY_NOTICES.md','DEPLOYMENT.txt'}
REQUIRED_REPORTS = ('README_REPORT.vi.md', 'BETA10_EXECUTIVE_SUMMARY.md', 'BETA9_ISSUE_CLOSURE_MATRIX.md', 'BETA10_ACCEPTANCE_MATRIX.md', 'GPU_HARDWARE_DEADLINE_VALIDATION.md', 'GPU_RELEASE_LIFECYCLE.md', 'LEXAR_RUNTIME_SDK_DIAGNOSTICS.md', 'LEXAR_CONTROLLER_BINDING.md', 'ASROCK_PCB_HARDWARE_VALIDATION.md', 'COOLMOON_PRODUCTION_VALIDATION.md', 'PRODUCTION_SESSION_LIFECYCLE.md', 'LIGHTING_RESTORATION_REPORT.md', 'MULTI_DEVICE_TARGETING.md', 'EFFECT_CAPABILITY_MATRIX.md', 'SDK_PORTABILITY_REPORT.md', 'DEVICE_OWNERSHIP_REPORT.md', 'INSTALLER_RUNTIME_REPORT.md', 'PERFORMANCE_COMPARISON.md', 'RESOURCE_RECOVERY.md', 'LEGACY_REGRESSION.md', 'KNOWN_LIMITATIONS.md')
REPORT_ZIP = 'HOSHIZORA-Beta10-report.zip'
BINARY_ZIP = 'HOSHIZORA-Beta10-windows-x64.zip'
ZIP_SUFFIXES = {'.md','.txt','.log','.json','.csv','.png','.jpg','.jpeg','.patch','.jsonl'}

def now(): return datetime.datetime.now(datetime.timezone(datetime.timedelta(hours=7))).isoformat()
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()
def pe_imports(path):
    """PE32+ import names, parsed as bytes; target is never executed."""
    data=path.read_bytes()
    def u16(o): return struct.unpack_from('<H',data,o)[0]
    def u32(o): return struct.unpack_from('<I',data,o)[0]
    pe=u32(0x3c)
    if data[:2]!=b'MZ' or data[pe:pe+4]!=b'PE\0\0': raise EvidenceError('Not a PE: '+str(path))
    optional=pe+24
    if u16(optional)!=0x20b: raise EvidenceError('Expected PE32+ x64: '+str(path))
    sections=optional+u16(pe+20)
    def offset(rva):
        for i in range(u16(pe+6)):
            base=sections+40*i;virtual=u32(base+12);size=max(u32(base+8),u32(base+16))
            if virtual<=rva<virtual+size: return u32(base+20)+rva-virtual
        raise EvidenceError('Invalid PE import RVA: '+str(path))
    rva=u32(optional+120)
    if not rva:return []
    cursor=offset(rva);names=[]
    for _ in range(256):
        name=u32(cursor+12)
        if not name:return sorted(set(names))
        start=offset(name);end=data.find(b'\0',start,start+260)
        if end<0:raise EvidenceError('Invalid PE dependency name')
        names.append(data[start:end].decode('ascii'));cursor+=20
    raise EvidenceError('Too many PE import descriptors')
def load(path): return json.loads(path.read_text(encoding='utf-8-sig'))
def revision(rows): return hashlib.sha256(json.dumps(rows,sort_keys=True,separators=(',',':')).encode('utf-8')).hexdigest()

def inventory(folders=INPUT_FOLDERS):
    paths=[BETA/'THIRD_PARTY_NOTICES.md']
    for folder in folders:
        for path in (BETA/folder).rglob('*'):
            if path.is_file() and '__pycache__' not in path.parts and path.suffix!='.pyc':
                if path.is_symlink(): raise EvidenceError('Redirected source: '+str(path))
                paths.append(path)
    return [dict(path=p.relative_to(BETA).as_posix(),bytes=p.stat().st_size,sha256=sha(p)) for p in sorted(paths)]

def snapshot_source():
    rows=inventory()
    result=dict(schema=2,kind='PRE_BUILD_SOURCE_FREEZE',captured_at=now(),source_root=str(BETA),version=VERSION,
        build_input_fingerprint=revision(rows),files=rows,
        scope='src/tests/tools/assets/installer plus embedded THIRD_PARTY_NOTICES.md; no build executed by this script')
    atomic_json(REPORT/'BUILD_SOURCE_REVISION.json',result)
    return result

def verify_build_source():
    path=REPORT/'BUILD_SOURCE_REVISION.json'
    if not path.is_file(): raise EvidenceError('No source snapshot. Run --snapshot-source immediately before final builds.')
    snapshot=load(path);current=inventory()
    if snapshot.get('kind')!='PRE_BUILD_SOURCE_FREEZE' or snapshot.get('version')!=VERSION or snapshot.get('files')!=current:
        expected={r['path']:r['sha256'] for r in snapshot.get('files',[])}
        actual={r['path']:r['sha256'] for r in current}
        changed=sorted(p for p in expected.keys()|actual.keys() if expected.get(p)!=actual.get(p))
        raise EvidenceError('Build inputs changed; snapshot/rebuild required: '+', '.join(changed))
    if snapshot.get('build_input_fingerprint')!=revision(current): raise EvidenceError('Source fingerprint mismatch')
    return snapshot

def pe_versions(path):
    """Read Windows resources; never execute target EXE."""
    api=ctypes.WinDLL('version',use_last_error=True)
    api.GetFileVersionInfoSizeW.argtypes=[wintypes.LPCWSTR,ctypes.POINTER(wintypes.DWORD)]
    api.GetFileVersionInfoSizeW.restype=wintypes.DWORD
    api.GetFileVersionInfoW.argtypes=[wintypes.LPCWSTR,wintypes.DWORD,wintypes.DWORD,ctypes.c_void_p]
    api.GetFileVersionInfoW.restype=wintypes.BOOL
    api.VerQueryValueW.argtypes=[ctypes.c_void_p,wintypes.LPCWSTR,ctypes.POINTER(ctypes.c_void_p),ctypes.POINTER(wintypes.UINT)]
    api.VerQueryValueW.restype=wintypes.BOOL
    ignored=wintypes.DWORD();size=api.GetFileVersionInfoSizeW(str(path),ctypes.byref(ignored))
    if not size: raise EvidenceError('Missing PE version resource: '+str(path))
    data=ctypes.create_string_buffer(size)
    if not api.GetFileVersionInfoW(str(path),0,size,data): raise EvidenceError('Cannot load version resource: '+str(path))
    def query(name):
        ptr=ctypes.c_void_p();length=wintypes.UINT()
        if not api.VerQueryValueW(data,name,ctypes.byref(ptr),ctypes.byref(length)): return None,0
        return ptr,length.value
    fixed,length=query('\\')
    if not fixed or length<52: raise EvidenceError('Invalid VS_FIXEDFILEINFO: '+str(path))
    words=ctypes.cast(fixed,ctypes.POINTER(wintypes.DWORD))
    if words[0]!=0xFEEF04BD: raise EvidenceError('Invalid fixed version signature')
    numeric=[words[2]>>16,words[2]&65535,words[3]>>16,words[3]&65535]
    product_numeric=[words[4]>>16,words[4]&65535,words[5]>>16,words[5]&65535]
    translation,count=query('\\VarFileInfo\\Translation')
    if not translation or count<4: raise EvidenceError('Missing version translation: '+str(path))
    language=ctypes.cast(translation,ctypes.POINTER(wintypes.WORD))
    prefix=f'\\StringFileInfo\\{language[0]:04x}{language[1]:04x}\\'
    strings={}
    for name in ('FileVersion','ProductVersion','ProductName','FileDescription'):
        ptr,count=query(prefix+name)
        strings[name]=ctypes.wstring_at(ptr,count).rstrip('\0') if ptr and count else ''
    if numeric!=[0,2,0,10] or product_numeric!=[0,2,0,10] or strings['FileVersion']!=VERSION or strings['ProductVersion']!=VERSION:
        raise EvidenceError(f'PE version inconsistent: {path.name}: {numeric} {strings}')
    return dict(numeric_file_version=numeric,numeric_product_version=product_numeric,**strings)

def verify_previous(*, write=True):
    rows=load(BETA/'baseline/previous-versions.json')
    for row in rows:
        path=BETA.parent/row['path']
        if not path.is_file() or sha(path)!=row['sha256']: raise EvidenceError('Previous beta changed: '+row['path'])
    result=dict(checked_at=now(),files_checked=len(rows),all_unchanged=True,inventory=str(BETA/'baseline/previous-versions.json'),inventory_sha256=sha(BETA/'baseline/previous-versions.json'),packaged_inventory='PREVIOUS_BETA_INVENTORY.json')
    if write:
        atomic_json(REPORT/'PREVIOUS_BETA_INVENTORY.json',rows)
        atomic_json(REPORT/'previous-beta-preservation.json',result)
    return result

def source_diff():
    previous=Path(load(REPORT/'BETA_ORIGIN.json')['previousBeta'])
    rows=inventory(INPUT_FOLDERS+('docs',))
    for p in sorted(BETA.iterdir()):
        if p.is_file() and p.suffix in ('.md','.txt') and not any(r['path']==p.name for r in rows): rows.append(dict(path=p.name,bytes=p.stat().st_size,sha256=sha(p)))
    current_paths={row['path'] for row in rows}
    old_paths=set()
    for folder in INPUT_FOLDERS+('docs',):
        old_paths.update(p.relative_to(previous).as_posix() for p in (previous/folder).rglob('*')
                         if p.is_file() and '__pycache__' not in p.parts and p.suffix!='.pyc')
    old_paths.update(p.name for p in previous.iterdir() if p.is_file() and p.suffix in ('.md','.txt'))
    rows.extend(dict(path=p,bytes=0,sha256=None) for p in sorted(old_paths-current_paths))
    patch=[]
    for row in sorted(rows,key=lambda r:r['path']):
        relative=row['path'];old=previous/relative;current=BETA/relative
        row['previous_sha256']=sha(old) if old.is_file() else None
        row['status']='deleted' if row['sha256'] is None else 'added' if row['previous_sha256'] is None else 'unchanged' if row['sha256']==row['previous_sha256'] else 'modified'
        if row['status']!='unchanged' and current.suffix in ('.h','.cpp','.rc','.manifest','.py','.ps1','.txt','.md','.svg'):
            before=old.read_text(encoding='utf-8-sig').splitlines(keepends=True) if old.is_file() else []
            after=current.read_text(encoding='utf-8-sig').splitlines(keepends=True) if current.is_file() else []
            patch.extend(difflib.unified_diff(before,after,fromfile='a/'+relative if old.is_file() else '/dev/null',tofile='b/'+relative if current.is_file() else '/dev/null'))
    result=dict(base=str(previous),target=str(BETA),captured_at=now(),files=sorted(rows,key=lambda r:r['path']))
    atomic_json(REPORT/'SOURCE_CHANGES.json',result)
    (REPORT/'SOURCE.patch').write_text(''.join(patch),encoding='utf-8')
    return result


def embedded_payload_hash(executable, resource_id):
    """Read RT_RCDATA from PE data resources without executing its entry point."""
    api=ctypes.WinDLL('kernel32',use_last_error=True)
    api.LoadLibraryExW.argtypes=[wintypes.LPCWSTR,wintypes.HANDLE,wintypes.DWORD]
    api.LoadLibraryExW.restype=wintypes.HMODULE
    api.FindResourceW.argtypes=[wintypes.HMODULE,ctypes.c_void_p,ctypes.c_void_p]
    api.FindResourceW.restype=ctypes.c_void_p
    api.LoadResource.argtypes=[wintypes.HMODULE,ctypes.c_void_p];api.LoadResource.restype=ctypes.c_void_p
    api.SizeofResource.argtypes=[wintypes.HMODULE,ctypes.c_void_p];api.SizeofResource.restype=wintypes.DWORD
    api.LockResource.argtypes=[ctypes.c_void_p];api.LockResource.restype=ctypes.c_void_p
    api.FreeLibrary.argtypes=[wintypes.HMODULE];api.FreeLibrary.restype=wintypes.BOOL
    module=api.LoadLibraryExW(str(executable),None,0x2) # LOAD_LIBRARY_AS_DATAFILE
    if not module: raise EvidenceError('Cannot open installer resources as data: '+str(executable))
    try:
        resource=api.FindResourceW(module,resource_id,10) # RT_RCDATA
        size=api.SizeofResource(module,resource) if resource else 0
        pointer=api.LockResource(api.LoadResource(module,resource)) if size else None
        if not pointer: raise EvidenceError('Missing installer payload resource: '+str(resource_id))
        return hashlib.sha256(ctypes.string_at(pointer,size)).hexdigest(),size
    finally: api.FreeLibrary(module)


def payload_inventory():
    payload=[]
    header=(BETA/'.generated/setup/payload_generated.h').read_text(encoding='utf-8-sig')
    matched=re.findall(r'\{(\d+),L"([^"]+)","([0-9a-f]{64})"\}',header)
    if len(matched)!=len(PAYLOAD_NAMES) or {name for _,name,_ in matched}!=PAYLOAD_NAMES or len({rid for rid,_,_ in matched})!=len(PAYLOAD_NAMES):
        raise EvidenceError('Installer payload list does not match the exact six owned runtime files')
    for resource_id,name,expected in matched:
        path=BETA/'dist'/name
        if not path.is_file(): path=BETA/'installer'/name if name=='DEPLOYMENT.txt' else BETA/name
        if not path.is_file() or sha(path)!=expected: raise EvidenceError('Installer payload mismatch: '+name)
        embedded,size=embedded_payload_hash(BETA/'dist/HoshizoraSetup-x64.exe',int(resource_id))
        if embedded!=expected or size!=path.stat().st_size: raise EvidenceError('Actual PE payload differs from declared source: '+name)
        payload.append(dict(name=name,resource_id=int(resource_id),source_path=str(path),bytes=size,sha256=expected,embedded_resource_verified=True))
    return payload


def verify_binary_freshness(snapshot):
    captured=datetime.datetime.fromisoformat(snapshot['captured_at']).timestamp()
    for name in RUNTIME_NAMES:
        path=BETA/'dist'/name
        if not path.is_file() or path.stat().st_mtime<captured:
            raise EvidenceError('Binary predates final source snapshot; rebuild required: '+name)

def verify_current_regression(snapshot):
    path=REPORT/'CURRENT_BINARY_REGRESSION.json'
    data=load(path)
    if data.get('sourceRevision')!=snapshot['build_input_fingerprint'] or not data.get('complete'):
        raise EvidenceError('Missing completed regression for the frozen source')
    expected={p.relative_to(BETA).as_posix():sha(p) for p in (BETA/'dist').rglob('*') if p.is_file()}
    actual={row['path']:row['sha256'].lower() for row in data['distribution']}
    if actual!=expected: raise EvidenceError('Regression distribution differs from final binaries')
    for row in data['runs']:
        if row['status']!='PASS': raise EvidenceError('Current regression failure: '+row['name'])
        for item in row['evidence']:
            evidence=REPORT/item['path']
            if not evidence.is_file() or sha(evidence)!=item['sha256'].lower():
                raise EvidenceError('Regression evidence changed: '+item['path'])
    adapter=load(REPORT/'logs/gui-adapter-Release-run.json')
    if adapter['exitCode']!=0 or adapter['workerHash'].lower()!=sha(BETA/'dist/HoshizoraService.exe'):
        raise EvidenceError('GUI adapter fixture did not execute the final worker')
    return dict(path=path.name,sha256=sha(path),scope='Offline current-binary and source-fixture regression; scope and executed binary hashes are recorded per run. Not hardware/installer GUI acceptance.')


def runtime_manifest(snapshot,status):
    verify_binary_freshness(snapshot)
    association=verify_current_regression(snapshot)
    payload=payload_inventory()
    versions={name:pe_versions(BETA/'dist'/name) for name in RUNTIME_NAMES}
    artifacts=[]
    for path in sorted((BETA/'dist').rglob('*')):
        if not path.is_file(): continue
        if path.suffix.lower() not in ('.exe','.dll','.txt','.md'): raise EvidenceError('Unexpected/debug artifact in dist: '+str(path))
        artifacts.append(dict(path=path.relative_to(BETA).as_posix(),absolute_path=str(path),bytes=path.stat().st_size,
                              sha256=sha(path),pe_version=versions.get(path.name),included_in_report_zip=False, included_in_binary_zip=True, build_file_modified_utc=datetime.datetime.fromtimestamp(path.stat().st_mtime,datetime.timezone.utc).isoformat(), dependencies=pe_imports(path) if path.suffix.lower() in ('.exe','.dll') else []))
    result=dict(schema=2,product='HOSHIZORA RGB Control Center',version=VERSION,generated_at=now(),overall_status=status,
        production_release=False,release_qualified=False,source_revision=snapshot['build_input_fingerprint'],source_snapshot='BUILD_SOURCE_REVISION.json',
        current_binary_regression=association,
        source_changes_sha256=sha(REPORT/'SOURCE_CHANGES.json'),artifacts=artifacts,installer_payload=payload,
        build_provenance_scope='Input fingerprint plus local build timestamps, PE metadata and embedded payload checks; not a reproducible-build or independent-attestation claim',
        installed_service_activated=False,hardware_status='See the four device validation reports and BETA10_ACCEPTANCE_MATRIX.md; historical optical evidence never qualifies a different binary',
        hardware_validation_reports=['GPU_HARDWARE_DEADLINE_VALIDATION.md','LEXAR_CONTROLLER_BINDING.md','ASROCK_PCB_HARDWARE_VALIDATION.md','COOLMOON_PRODUCTION_VALIDATION.md'],independent_binary_verification=False,
        binary_distribution=BINARY_ZIP,build_configuration='Release -O2 -s; C++17; x86_64-windows-gnu; HOSHIZORA_BETA_SAFE for app/service/session; Win32/GDI+',toolchain='Zig 0.15.2 (workspace pinned toolchain)',dependency_scope='PE import table lists linked system DLLs. Proprietary vendor DLLs are excluded from distribution. Explicit production sessions may bind the existing licensed local SDK or HID adapters; the installed Windows service is not activated. The project-owned iGameSpaceCalc.dll is included separately in the portable package. No independent binary/security audit claimed.')
    atomic_json(REPORT/'RELEASE_MANIFEST.json',result)
    return result

def report_files():
    files=[]
    for path in sorted(REPORT.rglob('*')):
        if not path.is_file(): continue
        if path.is_symlink() or path.suffix.lower() not in ZIP_SUFFIXES: raise EvidenceError('Unsupported/private report artifact: '+str(path))
        if any(p.lower() in ('vendor-captures','raw-captures','disassembly','private-debug') for p in path.relative_to(REPORT).parts):
            raise EvidenceError('Private capture directory cannot be packaged: '+str(path))
        files.append(path)
    return files

def verify_evidence():
    verify_index(REPORT)
    rows=load(REPORT/'EVIDENCE_INDEX.json')['files']
    actual={p.relative_to(REPORT).as_posix() for p in report_files() if p.name!='EVIDENCE_INDEX.json'}
    indexed=set()
    for row in rows:
        relative=Path(row['path'])
        if relative.is_absolute() or '..' in relative.parts or row['path'] in indexed: raise EvidenceError('Invalid/duplicate evidence path')
        indexed.add(row['path']);path=REPORT/relative
        if not path.is_file() or path.stat().st_size!=row['bytes'] or sha(path)!=row['sha256']: raise EvidenceError('Evidence checksum mismatch: '+row['path'])
    if actual!=indexed: raise EvidenceError('Evidence index file set mismatch')

def make_zip():
    archive=BETA/REPORT_ZIP;temporary=BETA/(REPORT_ZIP+'.tmp');files=report_files()
    with zipfile.ZipFile(temporary,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as output:
        for path in files: output.write(path,'report/'+path.relative_to(REPORT).as_posix())
    with zipfile.ZipFile(temporary) as zipped:
        if zipped.testzip() is not None or len(zipped.namelist())!=len(files): raise EvidenceError('ZIP CRC/count mismatch')
        for path in files:
            entry='report/'+path.relative_to(REPORT).as_posix()
            if hashlib.sha256(zipped.read(entry)).hexdigest()!=sha(path): raise EvidenceError('ZIP content mismatch: '+entry)
    temporary.replace(archive);value=sha(archive)
    (BETA/(REPORT_ZIP+'.sha256')).write_text(value+'  '+REPORT_ZIP+'\n',encoding='ascii')
    return dict(path=str(archive),bytes=archive.stat().st_size,sha256=value,files=len(files))

def binary_members():
    manifest=load(REPORT/'RELEASE_MANIFEST.json')
    items={row['path'][5:]:BETA/row['path'] for row in manifest['artifacts']}
    items.update({'THIRD_PARTY_NOTICES.md':BETA/'THIRD_PARTY_NOTICES.md',
      'DEPLOYMENT.txt':BETA/'installer/DEPLOYMENT.txt',
      'RELEASE_MANIFEST.json':REPORT/'RELEASE_MANIFEST.json',
      'BUILD_SOURCE_REVISION.json':REPORT/'BUILD_SOURCE_REVISION.json'})
    return items

def verify_binary_zip():
    archive=BETA/BINARY_ZIP;items=binary_members()
    sidecar=(BETA/(BINARY_ZIP+'.sha256')).read_text(encoding='ascii').split()
    if sidecar!=[sha(archive),BINARY_ZIP]:raise EvidenceError('Binary ZIP checksum mismatch')
    with zipfile.ZipFile(archive) as z:
        if len(z.namelist())!=len(items) or set(z.namelist())!=set(items) or z.testzip():raise EvidenceError('Binary ZIP member/CRC mismatch')
        for name,path in items.items():
            if hashlib.sha256(z.read(name)).hexdigest()!=sha(path):raise EvidenceError('Binary ZIP content mismatch: '+name)

def make_binary_zip():
    archive=BETA/BINARY_ZIP;temporary=BETA/(BINARY_ZIP+'.tmp')
    with zipfile.ZipFile(temporary,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
        for name,path in sorted(binary_members().items()):z.write(path,name)
    temporary.replace(archive)
    (BETA/(BINARY_ZIP+'.sha256')).write_text(sha(archive)+'  '+BINARY_ZIP+'\n',encoding='ascii')
    verify_binary_zip()
    return dict(path=str(archive),bytes=archive.stat().st_size,sha256=sha(archive),files=len(binary_members()))

def finalize(status):
    if BETA.name!='beta_version_10': raise EvidenceError('Packager pinned to beta_version_10')
    for name in REQUIRED_REPORTS:
        if not (REPORT/name).is_file() or not (REPORT/name).read_text(encoding='utf-8-sig').strip(): raise EvidenceError('Missing/empty completed report: '+name)
    snapshot=verify_build_source();preservation=verify_previous();changes=source_diff()
    screenshots=normalize_and_index(REPORT)
    if not screenshots: raise EvidenceError('No GUI screenshot evidence')
    manifest=runtime_manifest(snapshot,status)
    atomic_json(REPORT/'EVIDENCE_INDEX.json',dict(schema=2,generated_at=now(),files=[dict(path=p.relative_to(REPORT).as_posix(),bytes=p.stat().st_size,sha256=sha(p)) for p in report_files() if p.name!='EVIDENCE_INDEX.json']))
    binary_archive=make_binary_zip();verify_evidence();archive=make_zip()
    return dict(status=status,screenshots=len(screenshots),source_files=len(changes['files']),previous_files_preserved=preservation['files_checked'],runtime_artifacts=len(manifest['artifacts']),report_zip=archive,binary_zip=binary_archive)

def verify_delivery():
    snapshot=verify_build_source();verify_binary_freshness(snapshot);verify_previous(write=False);verify_evidence()
    verify_current_regression(snapshot)
    manifest=load(REPORT/'RELEASE_MANIFEST.json')
    if manifest.get('source_revision')!=snapshot['build_input_fingerprint'] or manifest.get('version')!=VERSION:
        raise EvidenceError('Release manifest source revision/version mismatch')
    if manifest.get('installer_payload')!=payload_inventory(): raise EvidenceError('Release manifest payload mismatch')
    expected={row['path']:row for row in manifest['artifacts']}
    actual={p.relative_to(BETA).as_posix():p for p in (BETA/'dist').rglob('*') if p.is_file()}
    if expected.keys()!=actual.keys(): raise EvidenceError('Runtime artifact file set changed')
    for relative,path in actual.items():
        row=expected[relative]
        if row['bytes']!=path.stat().st_size or row['sha256']!=sha(path): raise EvidenceError('Runtime artifact checksum mismatch: '+relative)
        if path.name in RUNTIME_NAMES and row.get('pe_version')!=pe_versions(path): raise EvidenceError('Runtime PE metadata changed: '+relative)
    verify_binary_zip()
    archive=BETA/REPORT_ZIP;sidecar=(BETA/(REPORT_ZIP+'.sha256')).read_text(encoding='ascii').split()
    if len(sidecar)!=2 or sidecar[0]!=sha(archive) or sidecar[1]!=REPORT_ZIP: raise EvidenceError('ZIP sidecar SHA-256 mismatch')
    files=report_files()
    with zipfile.ZipFile(archive) as zipped:
        expected_names={'report/'+p.relative_to(REPORT).as_posix() for p in files}
        if set(zipped.namelist())!=expected_names or len(zipped.namelist())!=len(expected_names) or zipped.testzip() is not None:
            raise EvidenceError('ZIP file list or CRC mismatch')
        for path in files:
            if hashlib.sha256(zipped.read('report/'+path.relative_to(REPORT).as_posix())).hexdigest()!=sha(path):
                raise EvidenceError('ZIP stale report content: '+str(path))


def main():
    parser=argparse.ArgumentParser(description=__doc__);group=parser.add_mutually_exclusive_group()
    group.add_argument('--snapshot-source',action='store_true');group.add_argument('--verify-only',action='store_true');group.add_argument('--verify-source',action='store_true')
    parser.add_argument('--status',choices=['PASS','PARTIAL','FAIL','NOT RUN','BLOCKED','HARDWARE UNVERIFIED'],default='PARTIAL')
    args=parser.parse_args()
    if args.snapshot_source:
        result=snapshot_source();print(json.dumps(dict(status='source snapshot recorded; no build run',revision=result['build_input_fingerprint'],files=len(result['files']))))
    elif args.verify_source:
        snapshot=verify_build_source();print('PASS frozen source: '+snapshot['build_input_fingerprint'])
    elif args.verify_only:
        verify_delivery();print('PASS: source revision, previous betas, runtime PE/resources/hashes, decoder/index, report hashes and ZIP match')
    else: print(json.dumps(finalize(args.status),ensure_ascii=False))

if __name__=='__main__':
    try: main()
    except (EvidenceError,OSError,ValueError,KeyError,zipfile.BadZipFile) as error: raise SystemExit('FAIL: '+str(error))

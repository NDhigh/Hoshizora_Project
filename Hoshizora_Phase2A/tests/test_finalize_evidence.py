"""Evidence generator integration tests in a private directory; no runtime is executed."""
import datetime
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

BASE=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(BASE/'tools'))
spec=importlib.util.spec_from_file_location('beta_evidence',BASE/'tools/Finalize-Beta-Evidence.py')
evidence=importlib.util.module_from_spec(spec)
spec.loader.exec_module(evidence)
from screenshot_evidence import EvidenceError, atomic_json

class FinalizerTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='finalizer-tests-',dir=BASE/'.generated')
        root=Path(self.temp.name)
        self.beta=root/'beta_version_5';self.previous=root/'beta_version_4';self.report=self.beta/'report'
        self.previous.mkdir();self.report.mkdir(parents=True)
        (self.beta/'src').mkdir();(self.previous/'src').mkdir()
        (self.beta/'THIRD_PARTY_NOTICES.md').write_text('Fixture notices included in build inputs.\n',encoding='utf-8')
        (self.beta/'src/file.cpp').write_text('int beta3;\n',encoding='utf-8')
        self.patches=[mock.patch.object(evidence,'BETA',self.beta),mock.patch.object(evidence,'REPORT',self.report)]
        for patch in self.patches:patch.start()
        atomic_json(self.report/'BETA_ORIGIN.json',{'previousBeta':str(self.previous)})

    def tearDown(self):
        for patch in reversed(self.patches):patch.stop()
        self.temp.cleanup()

    def test_snapshot_detects_source_change_addition_and_removal(self):
        snapshot=evidence.snapshot_source()
        self.assertEqual(evidence.verify_build_source(),snapshot)
        source=self.beta/'src/file.cpp';original=source.read_bytes()
        for action in ('edit','add','delete'):
            with self.subTest(action=action):
                if action=='edit':source.write_text('changed\n',encoding='utf-8')
                elif action=='add':(self.beta/'src/extra.h').write_text('added\n',encoding='utf-8')
                else:source.unlink()
                with self.assertRaisesRegex(EvidenceError,'Build inputs changed'):evidence.verify_build_source()
                source.write_bytes(original)
                (self.beta/'src/extra.h').unlink(missing_ok=True)
        self.assertEqual(evidence.verify_build_source(),snapshot)

    def test_patch_records_added_modified_and_deleted_source(self):
        (self.previous/'src/file.cpp').write_text('int beta2;\n',encoding='utf-8')
        (self.previous/'src/removed.h').write_text('int removed;\n',encoding='utf-8')
        (self.beta/'src/added.h').write_text('int added;\n',encoding='utf-8')
        result=evidence.source_diff();rows={row['path']:row for row in result['files']}
        self.assertEqual(rows['src/file.cpp']['status'],'modified')
        self.assertEqual(rows['src/removed.h']['status'],'deleted')
        self.assertEqual(rows['src/added.h']['status'],'added')
        patch=(self.report/'SOURCE.patch').read_text(encoding='utf-8')
        self.assertIn('--- a/src/removed.h\n+++ /dev/null',patch)
        self.assertIn('--- /dev/null\n+++ b/src/added.h',patch)
        self.assertIn('-int beta2;\n+int beta3;',patch)

    def test_every_runtime_binary_must_postdate_source_snapshot(self):
        snapshot=evidence.snapshot_source();stamp=datetime.datetime.fromisoformat(snapshot['captured_at']).timestamp()
        (self.beta/'dist').mkdir()
        for name in evidence.RUNTIME_NAMES:
            path=self.beta/'dist'/name;path.write_bytes(b'fixture');os.utime(path,(stamp+2,stamp+2))
        evidence.verify_binary_freshness(snapshot)
        for name in evidence.RUNTIME_NAMES:
            path=self.beta/'dist'/name;os.utime(path,(stamp-2,stamp-2))
            with self.assertRaisesRegex(EvidenceError,'predates'):evidence.verify_binary_freshness(snapshot)
            os.utime(path,(stamp+2,stamp+2))

    def test_payload_allowlist_rejects_duplicate_missing_or_unknown_names(self):
        setup=self.beta/'.generated/setup';setup.mkdir(parents=True)
        names=sorted(evidence.PAYLOAD_NAMES)
        for malformed in (names[:-1],names[:-1]+[names[0]],names[:-1]+['unexpected.dll']):
            header='\n'.join('{%d,L"%s","%s"}'%(200+i,n,'0'*64) for i,n in enumerate(malformed))
            (setup/'payload_generated.h').write_text(header,encoding='utf-8')
            with self.assertRaisesRegex(EvidenceError,'exact six'):evidence.payload_inventory()

    def test_generated_header_cannot_hide_mismatching_embedded_bytes(self):
        setup=self.beta/'.generated/setup';setup.mkdir(parents=True);(self.beta/'dist').mkdir()
        names=sorted(evidence.PAYLOAD_NAMES);digest=hashlib.sha256(b'fixture').hexdigest()
        for name in names:(self.beta/'dist'/name).write_bytes(b'fixture')
        header='\n'.join('{%d,L"%s","%s"}'%(200+i,n,digest) for i,n in enumerate(names))
        (setup/'payload_generated.h').write_text(header,encoding='utf-8')
        with mock.patch.object(evidence,'embedded_payload_hash',return_value=('0'*64,7)):
            with self.assertRaisesRegex(EvidenceError,'Actual PE payload'):evidence.payload_inventory()
        with mock.patch.object(evidence,'embedded_payload_hash',return_value=(digest,7)):
            rows=evidence.payload_inventory()
        self.assertEqual({row['name'] for row in rows},evidence.PAYLOAD_NAMES)
        self.assertTrue(all(row['embedded_resource_verified'] for row in rows))

    def test_report_index_detects_replaced_and_extra_evidence(self):
        from PIL import Image
        (self.report/'screenshots').mkdir();Image.new('RGB',(37,29)).save(self.report/'screenshots/fixture.png')
        evidence.normalize_and_index(self.report)
        rows=[dict(path=p.relative_to(self.report).as_posix(),bytes=p.stat().st_size,sha256=evidence.sha(p)) for p in evidence.report_files()]
        atomic_json(self.report/'EVIDENCE_INDEX.json',{'files':rows})
        evidence.verify_evidence()
        original=(self.report/'BETA_ORIGIN.json').read_bytes()
        (self.report/'BETA_ORIGIN.json').write_bytes(b'{}')
        with self.assertRaisesRegex(EvidenceError,'checksum'):evidence.verify_evidence()
        (self.report/'BETA_ORIGIN.json').write_bytes(original)
        (self.report/'extra.log').write_text('not indexed',encoding='utf-8')
        with self.assertRaisesRegex(EvidenceError,'file set'):evidence.verify_evidence()

    def test_zip_contains_exact_report_bytes(self):
        (self.report/'checks.log').write_text('PASS observed\nWARNING unverified\n',encoding='utf-8')
        result=evidence.make_zip()
        self.assertEqual(result['sha256'],evidence.sha(self.beta/evidence.REPORT_ZIP))
        import zipfile
        with zipfile.ZipFile(self.beta/evidence.REPORT_ZIP) as archive:
            self.assertEqual(archive.read('report/checks.log'),(self.report/'checks.log').read_bytes())
            self.assertEqual(set(archive.namelist()),{'report/checks.log','report/BETA_ORIGIN.json'})

    def test_actual_pe_version_reader_checks_built_gui_without_execution(self):
        binary=BASE/'dist/Hoshizora.exe'
        self.assertTrue(binary.is_file(),'Build GUI before running finalizer tests')
        result=evidence.pe_versions(binary)
        self.assertEqual(result['FileVersion'],evidence.VERSION)
        self.assertEqual(result['numeric_product_version'],[0,2,0,10])
        with self.assertRaisesRegex(EvidenceError,'Missing installer payload'):
            evidence.embedded_payload_hash(binary,65534)

    def test_binary_zip_rejects_replaced_payload_even_with_updated_zip_hash(self):
        import zipfile
        (self.beta/'dist').mkdir()
        (self.beta/'dist/Hoshizora.exe').write_bytes(b'unit test payload; not a delivered binary')
        (self.beta/'installer').mkdir()
        (self.beta/'installer/DEPLOYMENT.txt').write_text('test deployment',encoding='utf-8')
        (self.beta/'THIRD_PARTY_NOTICES.md').write_text('test notices',encoding='utf-8')
        atomic_json(self.report/'RELEASE_MANIFEST.json',{'artifacts':[{'path':'dist/Hoshizora.exe'}]})
        evidence.snapshot_source()
        result=evidence.make_binary_zip()
        evidence.verify_binary_zip()
        archive=self.beta/evidence.BINARY_ZIP
        with zipfile.ZipFile(archive) as z: contents={n:z.read(n) for n in z.namelist()}
        contents['Hoshizora.exe']=b'replaced'
        with zipfile.ZipFile(archive,'w') as z:
            for name,data in contents.items():z.writestr(name,data)
        (self.beta/(evidence.BINARY_ZIP+'.sha256')).write_text(evidence.sha(archive)+'  '+evidence.BINARY_ZIP+'\n',encoding='ascii')
        with self.assertRaisesRegex(EvidenceError,'content mismatch'):evidence.verify_binary_zip()

if __name__=='__main__':unittest.main(verbosity=2)

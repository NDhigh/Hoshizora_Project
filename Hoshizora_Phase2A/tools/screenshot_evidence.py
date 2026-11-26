"""Decoder-verified screenshot evidence. Never infers format from a filename.

Only report screenshots are normalized. Renaming preserves capture bytes and the
provenance journal records the original path. No image is rendered or recompressed.
"""
from __future__ import annotations

import hashlib
import io
import json
import os
from pathlib import Path
import warnings

from PIL import Image, ImageFile, UnidentifiedImageError

PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'
FORMATS = {'PNG': ('image/png', '.png'), 'JPEG': ('image/jpeg', '.jpg')}
MAX_BYTES = 64 * 1024 * 1024
MAX_PIXELS = 24_000_000
MAX_DIMENSION = 16384
ImageFile.LOAD_TRUNCATED_IMAGES = False


class EvidenceError(ValueError):
    """A capture or evidence index is invalid; callers must not mark it PASS."""


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def detect_format(data: bytes) -> str:
    if data.startswith(PNG_SIGNATURE):
        return 'PNG'
    if data.startswith(b'\xff\xd8\xff'):
        return 'JPEG'
    raise EvidenceError('Unsupported image signature: expected PNG or JPEG')


def inspect_image(path: Path | str, *, require_extension: bool = True) -> dict:
    path = Path(path)
    if path.is_symlink() or not path.is_file():
        raise EvidenceError(f'Not a regular screenshot file: {path}')
    size = path.stat().st_size
    if not 0 < size <= MAX_BYTES:
        raise EvidenceError(f'Screenshot size exceeds 64 MiB or is empty: {path}')
    data = path.read_bytes()
    fmt = detect_format(data)
    if fmt == 'JPEG' and not data.endswith(b'\xff\xd9'):
        raise EvidenceError(f'Truncated JPEG or unexpected trailing payload: {path}')
    # verify() checks container integrity (including PNG CRCs); load() separately
    # decodes all pixel data. Header dimensions alone do not prove a valid image.
    try:
        with warnings.catch_warnings():
            warnings.simplefilter('error', Image.DecompressionBombWarning)
            with Image.open(io.BytesIO(data)) as image:
                if image.format != fmt:
                    raise EvidenceError(f'Signature and decoder disagree: {path}')
                width, height = image.size
                if not 0 < width <= MAX_DIMENSION or not 0 < height <= MAX_DIMENSION or width * height > MAX_PIXELS:
                    raise EvidenceError(f'Screenshot dimensions exceed evidence bounds: {path}')
                if getattr(image, 'n_frames', 1) != 1:
                    raise EvidenceError(f'Animated captures are not supported: {path}')
                image.verify()
            with Image.open(io.BytesIO(data)) as image:
                image.load()
                if image.size != (width, height) or image.format != fmt:
                    raise EvidenceError(f'Inconsistent decoded screenshot metadata: {path}')
    except (OSError, SyntaxError, UnidentifiedImageError, Image.DecompressionBombWarning, Image.DecompressionBombError) as error:
        raise EvidenceError(f'Cannot decode complete screenshot {path}: {error}') from error
    expected_suffixes = {'.png'} if fmt == 'PNG' else {'.jpg', '.jpeg'}
    if require_extension and path.suffix.lower() not in expected_suffixes:
        raise EvidenceError(f'Extension does not match {fmt} bytes: {path}')
    return dict(format=fmt, mime_type=FORMATS[fmt][0], width=width, height=height,
                bytes=len(data), sha256=digest(data), decoder='Pillow',
                decoder_verified=True)


def atomic_json(path: Path, obj: object) -> None:
    temporary = path.with_name(path.name + f'.tmp-{os.getpid()}')
    try:
        with temporary.open('x', encoding='utf-8', newline='\n') as out:
            json.dump(obj, out, ensure_ascii=False, indent=2)
            out.write('\n')
            out.flush()
            os.fsync(out.fileno())
        os.replace(temporary, path)
    finally:
        if temporary.exists():
            temporary.unlink()


def screenshot_files(report: Path) -> list[Path]:
    directory = report / 'screenshots'
    if not directory.is_dir() or directory.is_symlink():
        raise EvidenceError(f'Missing or redirected screenshots directory: {directory}')
    files = []
    for path in sorted(directory.iterdir()):
        if path.is_symlink() or not path.is_file():
            raise EvidenceError(f'Only regular captures belong in screenshots/: {path}')
        files.append(path)
    return files


def normalize_and_index(report: Path | str) -> list[dict]:
    report = Path(report).resolve()
    provenance_path = report / 'SCREENSHOT_PROVENANCE.json'
    old = []
    if provenance_path.exists():
        old = json.loads(provenance_path.read_text(encoding='utf-8-sig'))
        if not isinstance(old, list):
            raise EvidenceError('Screenshot provenance must be an array')
    previous = {(row['file'], row['sha256']): row for row in old}
    plans = []
    target_names = set()
    for source in screenshot_files(report):
        metadata = inspect_image(source, require_extension=False)
        target = source.with_suffix(FORMATS[metadata['format']][1])
        # Fail before any rename, including a PNG/JPEG sharing the same stem.
        if target.name.lower() in target_names or (target != source and target.exists()):
            raise EvidenceError(f'Normalization would overwrite another capture: {target}')
        target_names.add(target.name.lower())
        current_relative = source.relative_to(report).as_posix()
        prior = previous.get((current_relative, metadata['sha256']))
        original_path = prior['original_path'] if prior else str(source)
        row = dict(file=target.relative_to(report).as_posix(), original_path=original_path,
                   normalization='byte-preserving extension correction' if Path(original_path).suffix.lower() != target.suffix.lower() else 'none',
                   **metadata)
        plans.append((source, target, row))
    # Record provenance before mutation so an interrupted rename can be audited.
    # On restart both original and target paths resolve through this journal.
    journal = [row for _, _, row in plans]
    atomic_json(provenance_path, journal)
    for source, target, _ in plans:
        if source != target:
            source.rename(target)
    rows = [row for _, _, row in plans]
    atomic_json(report / 'SCREENSHOT_INDEX.json', rows)
    verify_index(report, rows)
    return rows


def verify_index(report: Path | str, rows: list[dict] | None = None) -> None:
    report = Path(report).resolve()
    if rows is None:
        rows = json.loads((report / 'SCREENSHOT_INDEX.json').read_text(encoding='utf-8-sig'))
    if not isinstance(rows, list):
        raise EvidenceError('Screenshot index must be an array')
    actual_files = {p.relative_to(report).as_posix() for p in screenshot_files(report)}
    indexed = set()
    for row in rows:
        if not isinstance(row, dict) or not isinstance(row.get('file'), str):
            raise EvidenceError('Screenshot index entry lacks a file path')
        relative = Path(row['file'])
        if relative.is_absolute() or '..' in relative.parts or relative.parent.as_posix() != 'screenshots':
            raise EvidenceError(f'Invalid screenshot index path: {relative}')
        name = relative.as_posix()
        if name in indexed:
            raise EvidenceError(f'Duplicate screenshot index path: {name}')
        indexed.add(name)
        actual = inspect_image(report / relative)
        for key, value in actual.items():
            if row.get(key) != value:
                raise EvidenceError(f'Index mismatch for {name}: {key}: {row.get(key)!r} != {value!r}')
        if not isinstance(row.get('original_path'), str) or not Path(row['original_path']).is_absolute():
            raise EvidenceError(f'Original capture path is missing: {name}')
    if indexed != actual_files:
        raise EvidenceError(f'Index file set mismatch: missing={actual_files-indexed}, stale={indexed-actual_files}')


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('report', type=Path)
    parser.add_argument('--verify-only', action='store_true')
    args = parser.parse_args()
    if args.verify_only:
        verify_index(args.report)
        print('PASS: screenshot index matches signature, decoder, extension, dimensions and SHA-256')
    else:
        result = normalize_and_index(args.report)
        print(f'PASS: {len(result)} screenshots decoded and indexed without recompression')

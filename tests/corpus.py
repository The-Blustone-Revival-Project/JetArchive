"""Verify archive round trips against locally supplied, read-only fixtures."""

import argparse
from pathlib import Path
import subprocess
import tempfile
from zipfile import ZipFile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--apk', type=Path, action='append', default=[])
    parser.add_argument('--packs', type=Path, action='append', default=[])
    options = parser.parse_args()
    cli = options.cli.resolve(strict=True)
    count = 0

    with tempfile.TemporaryDirectory(prefix='corpus-', dir=Path.cwd()/'build') as work:
        source, result = Path(work)/'fixture.jet', Path(work)/'roundtrip.jet'

        def compare(label, payload):
            nonlocal count
            source.write_bytes(payload)
            run = subprocess.run([cli, 'repack', source, result], capture_output=True)
            if run.returncode:
                raise RuntimeError(f'{label}: {run.stderr.decode(errors="replace")}')
            if result.read_bytes() != payload:
                raise RuntimeError(f'{label}: bytes changed')
            result.unlink()
            count += 1

        for apk in options.apk:
            with ZipFile(apk) as archive:
                for member in archive.namelist():
                    if Path(member).suffix.lower() in ('.jet', '.jt2'):
                        compare(f'{apk.name}/{member}', archive.read(member))
        for directory in options.packs:
            for pack in sorted(directory.iterdir()):
                if pack.is_file() and pack.suffix.lower() in ('.jet', '.jt2'):
                    compare(str(pack), pack.read_bytes())
    if not count:
        raise RuntimeError('no fixture packs found')
    print(f'{count} pack round trips preserved every byte')


if __name__ == '__main__':
    main()

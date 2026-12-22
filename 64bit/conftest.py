"""Vox Deorum: keep VP64 pytest runs and their child processes in ticket scratch."""
import os
import tempfile
from pathlib import Path


def pytest_configure(config):
    """Give tempfile and pytest a writable parent while preserving explicit --basetemp."""
    scratch = os.environ.get("SLOTH_SCRATCH")
    if scratch:
        temp = Path(scratch) / "test-temp"
        temp.mkdir(parents=True, exist_ok=True)
        tempfile.tempdir = str(temp)
        os.environ.update(TMPDIR=str(temp), TEMP=str(temp), TMP=str(temp))

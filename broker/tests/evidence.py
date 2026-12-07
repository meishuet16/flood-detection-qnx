"""Preserve previous raw evidence before a repeated test writes latest paths."""
from pathlib import Path
import shutil,time
_archived=set()
def preserve(directory):
 directory=Path(directory)
 if directory in _archived:return
 _archived.add(directory)
 files=[p for p in directory.iterdir() if p.is_file()] if directory.exists() else []
 if files:
  archive=directory/'history'/str(time.time_ns());archive.mkdir(parents=True)
  for p in files:shutil.copy2(p,archive/p.name)

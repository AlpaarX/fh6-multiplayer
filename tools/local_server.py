#!/usr/bin/env python3
"""Stable developer entry for the installed server.local_host controller."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from server.local_host import main
if __name__=='__main__':raise SystemExit(main())

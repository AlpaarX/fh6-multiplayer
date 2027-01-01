#!/usr/bin/env python3
"""Compatibility entry point; canonical implementation is in server.services."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from server.services.profiles import *  # Preserve existing developer/service imports.

if __name__ == "__main__":
    main()

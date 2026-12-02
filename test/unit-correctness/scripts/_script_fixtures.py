"""Executable Python fixtures pinned to the running test interpreter."""
from __future__ import annotations

import shlex
import sys


def python_script(body: str) -> str:
    # A POSIX shebang cannot quote an interpreter path containing spaces.
    # The shell exec is a docstring to Python, so either entry keeps argv intact.
    return ('#!/bin/sh\n""":"\n'
            f'exec {shlex.quote(sys.executable)} "$0" "$@"\n'
            '":"""\n' + body)

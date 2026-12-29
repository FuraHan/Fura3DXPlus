"""Says whether every build.py name that setup.py and setup_termux.py use still exists (run it after a sync from upstream and before a
release): 1.3.1 renamed one, and every conversion of the Export version crashed. Exit code 1 when one is missing."""
import ast
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, ROOT)
import build  # noqa: E402

missing = []
for rel, alias in (("setup.py", "B"), ("tools/setup_termux.py", "build")):
    for n in ast.walk(ast.parse(open(os.path.join(ROOT, rel), encoding="utf-8").read())):
        if isinstance(n, ast.Attribute) and isinstance(n.value, ast.Name) and n.value.id == alias and not hasattr(build, n.attr):
            missing.append("%s:%d: build.py has no %s" % (rel, n.lineno, n.attr))
print("\n".join(missing) or "setup.py and build.py fit together")
sys.exit(1 if missing else 0)

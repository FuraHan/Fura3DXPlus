"""The two game folders of the Setup app, chosen in either order (setup.py two_dumps). Run: python3 tools/test/dumps_test.py"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
import setup  # noqa: E402

KIND = {"/e": "Export", "/j": "Japan", "/j2": "Japan", "/x": None}
setup.find_game = lambda p: p if p in KIND else None
setup.identify = lambda p: ("md5" + p, KIND[p], None, "")
setup.gemballa.problem = lambda p: None if KIND.get(p) == "Japan" else "not the Japan version"


def places(first, second):
    d, md5, j = setup.two_dumps(first, second)
    return d["path"], md5, j["path"], bool(j["problem"])


assert places("/e", "/j") == places("/j", "/e") == ("/e", "md5/e", "/j", False)  # either order
assert places("/j", "") == places("", "/j") == places("/j", "/j") == ("/j", "md5/j", "", False)  # the Japan version alone
assert places("", "/e") == places("/e", "") == ("/e", "md5/e", "", False)
assert places("/j", "/j2") == ("/j", "md5/j", "/j2", True) and places("/j", "/x")[3] and places("/j", "/gone")[3] and places("/e", "/e")[3]  # stays, with a reason
assert places("", "") == ("", None, "", False)
print("the two game folders: all good")

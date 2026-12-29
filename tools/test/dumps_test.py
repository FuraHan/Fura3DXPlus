"""The two game folders of the Setup app, chosen in either order (setup.py two_dumps), and what the text menu's answers build. Run: python3 tools/test/dumps_test.py"""
import argparse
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


def menu(*answers, **given):
    """what the menu starts for these answers"""
    did, left = [], list(answers)
    setup.say = lambda s: None
    args = argparse.Namespace(**dict(dict(arcade=None, gemballa=None, full=False, no_media=False, auto_yes=False, keep_data=False, edition="full", lite=False, icon=None,
                                          opt="-O2", jobs=None, no_embed=False, novk=False, abi="arm64", scenery="none", cars="half", roads="half", bgm_kbps=64, ghosts=20,
                                          movies=False, night=False), **given))
    setup.ask = lambda q, d="": left.pop(0) or d
    setup.available_platforms, setup.host_platform = lambda: ["linux", "switch", "android"], lambda: "linux"
    setup.earlier_builds = lambda: ["/old"]
    setup.run_data_pipeline = lambda *a, **k: did.append("data") or 0
    setup.run_platform_builds = lambda targets, lite, mini_args, **k: did.append((targets, "lite" if lite else "full", bool(mini_args))) or 0
    setup.take_earlier = lambda p: did.append(p) or 0
    assert setup.interactive_main(args) == 0 and not left, left
    return did


assert menu("2", "", "") == [(["linux"], "full", False)]
assert menu("2", "2", "1,2", "") == [(["linux", "switch"], "lite", False)]  # (the last answer: the Switch icon)
assert menu("2", "", "", edition="lite") == menu("2", "", "", lite=True) == [(["linux"], "lite", False)]
assert menu("3", "4") == ["data", (["android"], "lite", True)] and menu("3", "3") == ["data", (["android"], "full", True)]
assert menu("6", "") == ["/old"] and menu("6", "q") == [] and menu("6", "/zip") == ["/zip"] and menu("q") == []
print("the text menu: all good")

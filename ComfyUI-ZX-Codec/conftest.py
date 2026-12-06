import sys

import pytest

collect_ignore = ["__init__.py"]


@pytest.hookimpl(hookwrapper=True)
def pytest_runtest_setup(item):
    # The package collector imports the hyphenated directory as bare __init__.
    # Reuse the real package for that hook only, so its relative imports work.
    with pytest.MonkeyPatch.context() as patch:
        if item.path.name == "test_comfyui_nodes.py":
            patch.setitem(sys.modules, "__init__", sys.modules["ComfyUI_ZX_Codec"])
        yield

"""Chay verify_ui.py (tuong phan AA tren moi nen, bo goc 10/6/3, font cuc bo, khong emoji). Mat khoang 1,5 phut."""
import pytest

pytest.importorskip("playwright")
pytest.importorskip("PIL")
pytest.importorskip("numpy")


def test_verify_ui(capsys):
    import verify_ui
    try:
        rc = verify_ui.main()
    except Exception as e:
        if "Executable doesn't exist" in str(e):
            pytest.skip("chua tai Chromium cua Playwright")
        raise
    out = capsys.readouterr().out
    assert rc == 0, out

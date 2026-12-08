from retro.apps import installed_apps


def test_installed(tmp_path):
    (tmp_path / "a.desktop").write_text("[Desktop Entry]\nName=Files\nName[vi]=Tep\nExec=x\n", encoding="utf-8")
    (tmp_path / "b.desktop").write_text("[Desktop Entry]\nName=Hidden\nNoDisplay=true\n")
    (tmp_path / "c.desktop").write_text("[Desktop Entry]\nName=Telegram\n")
    (tmp_path / "d.desktop").write_text("rac khong phai ini")
    assert installed_apps([tmp_path, tmp_path / "none"]) == [("Telegram", "Telegram"), ("Tep", "Files")]

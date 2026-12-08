import json
import os

import pytest

from retro.config import Config


def test_corrupt_file_untouched(tmp_path, caplog):
    p = tmp_path / "config.json"
    raw = b"\xff not json {"
    p.write_bytes(raw)
    cfg = Config.load(p)
    assert cfg.apps == {} and cfg.port_override is None
    assert p.read_bytes() == raw
    assert "cau hinh hong" in caplog.text


def test_wrong_types_skip_bad_keep_good(tmp_path):
    p = tmp_path / "config.json"
    p.write_text(json.dumps({"apps": {
        "Good": {"enabled": True, "sound": False, "added_by_user": True},
        "Bad1": {"enabled": "yes", "sound": True},
        "Bad2": 5,
    }, "port_override": 7}))
    cfg = Config.load(p)
    assert list(cfg.apps) == ["Good"]
    assert cfg.apps["Good"].sound is False and cfg.apps["Good"].added_by_user
    assert cfg.port_override is None


def test_missing_file_defaults(tmp_path):
    assert Config.load(tmp_path / "nope" / "c.json").apps == {}


def test_save_roundtrip(tmp_path):
    p = tmp_path / "d" / "config.json"
    cfg = Config.load(p)
    from retro.config import AppRule
    cfg.apps["Thunderbird"] = AppRule(True, True, False)
    cfg.save()
    assert Config.load(p).apps["Thunderbird"].enabled


def test_save_failure_keeps_old(tmp_path, monkeypatch):
    p = tmp_path / "config.json"
    p.write_text('{"apps": {}}')
    old = p.read_bytes()
    cfg = Config.load(p)
    cfg.port_override = "/dev/x"

    def boom(*a, **k):
        raise OSError(28, "No space left on device")
    monkeypatch.setattr(os, "replace", boom)
    with pytest.raises(OSError):
        cfg.save()
    assert p.read_bytes() == old
    assert not (tmp_path / "config.json.tmp").exists()


def test_bg_roundtrip_and_bad_values(tmp_path):
    p = tmp_path / "config.json"
    p.write_text(json.dumps({"bg": {"mode": "color", "path": "", "preset": "mist-lake", "color": "#ABCDEF", "alpha": 80}}))
    cfg = Config.load(p)
    assert (cfg.bg.mode, cfg.bg.preset, cfg.bg.color, cfg.bg.alpha) == ("color", "mist-lake", "#abcdef", 80)
    cfg.save()
    assert Config.load(p).bg.alpha == 80
    p.write_text(json.dumps({"bg": {"mode": "../x", "path": "", "preset": "../../etc", "color": "red", "alpha": 5}}))
    cfg = Config.load(p)
    assert (cfg.bg.mode, cfg.bg.preset, cfg.bg.color, cfg.bg.alpha) == ("theme", "forest-mist", "#d9d3bd", 50)

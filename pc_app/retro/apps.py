"""Danh sach app da cai, doc tu file .desktop (bo NoDisplay=true)."""
import configparser
from pathlib import Path

DIRS = [Path("/usr/share/applications"), Path.home() / ".local/share/applications"]


def _parse(p: Path):
    cp = configparser.RawConfigParser(strict=False, interpolation=None)
    cp.optionxform = str
    try:
        cp.read_string(p.read_text(encoding="utf-8", errors="replace"))
    except (configparser.Error, OSError):
        return None
    if not cp.has_section("Desktop Entry"):
        return None
    e = cp["Desktop Entry"]
    if e.get("NoDisplay", "").strip().lower() == "true":
        return None
    name = e.get("Name", "").strip()
    if not name:
        return None
    return e.get("Name[vi]", "").strip() or name, name


def installed_apps(dirs: list[Path] | None = None) -> list[tuple[str, str]]:
    seen: dict[str, tuple[str, str]] = {}
    for d in (DIRS if dirs is None else dirs):
        try:
            files = sorted(Path(d).glob("*.desktop"))
        except OSError:
            continue
        for f in files:
            r = _parse(f)
            if r:
                seen[r[1].casefold()] = r
    return sorted(seen.values(), key=lambda t: t[0].casefold())

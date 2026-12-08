"""Cau hinh ~/.config/retro/config.json. Chi luu ten app, bat/tat, keu/im, nen, cong; khong luu noi dung thong bao."""
import json
import logging
import os
import re
from dataclasses import dataclass, field
from pathlib import Path

log = logging.getLogger("retro.config")
BG_MODES = ("theme", "image", "color")
BG_PRESETS = ("forest-mist", "mist-lake", "mist-slope")
COLOR_RE = re.compile(r"^#[0-9a-fA-F]{6}$")
ALPHA_MIN, ALPHA_MAX = 50, 96


@dataclass
class AppRule:
    enabled: bool = False
    sound: bool = True
    added_by_user: bool = False


@dataclass
class BgSetting:
    mode: str = "theme"  # theme (anh co san, ten o preset) | image (anh cua nguoi dung, ten file o path) | color
    path: str = ""
    preset: str = "forest-mist"
    color: str = "#d9d3bd"
    alpha: int = 69  # do mo kinh, %; giao dien tu nang len neu anh qua toi


@dataclass
class Config:
    path: Path | None = None
    apps: dict[str, AppRule] = field(default_factory=dict)
    bg: BgSetting = field(default_factory=BgSetting)
    port_override: str | None = None
    corrupt: bool = False  # file hong luc nap: khong ghi de cho toi khi nguoi dung luu

    @staticmethod
    def load(path: Path) -> "Config":
        cfg = Config(path=Path(path))
        try:
            raw = cfg.path.read_bytes()
        except FileNotFoundError:
            return cfg
        except OSError as e:
            log.warning("khong doc duoc cau hinh (%s): dung mac dinh", e)
            cfg.corrupt = True
            return cfg
        try:
            d = json.loads(raw)
            if not isinstance(d, dict):
                raise ValueError("goc khong phai object")
        except (ValueError, RecursionError) as e:
            log.warning("cau hinh hong (%s): dung mac dinh, giu nguyen file toi khi luu", e)
            cfg.corrupt = True
            return cfg
        apps = d.get("apps")
        if isinstance(apps, dict):
            for name, r in apps.items():
                if (isinstance(r, dict) and isinstance(r.get("enabled"), bool) and isinstance(r.get("sound"), bool)
                        and isinstance(r.get("added_by_user", False), bool)):
                    cfg.apps[name] = AppRule(r["enabled"], r["sound"], r.get("added_by_user", False))
                else:
                    log.warning("bo muc app sai kieu: %r", name)
                    cfg.corrupt = True
        elif apps is not None:
            log.warning("'apps' sai kieu: bo qua")
            cfg.corrupt = True
        bg = d.get("bg")
        if isinstance(bg, dict) and isinstance(bg.get("mode"), str) and isinstance(bg.get("path", ""), str):
            cfg.bg = BgSetting(bg["mode"] if bg["mode"] in BG_MODES else "theme", bg.get("path", ""))
            if bg.get("preset") in BG_PRESETS:
                cfg.bg.preset = bg["preset"]
            col = bg.get("color")
            if isinstance(col, str) and COLOR_RE.match(col):
                cfg.bg.color = col.lower()
            al = bg.get("alpha")
            if isinstance(al, int) and not isinstance(al, bool):
                cfg.bg.alpha = max(ALPHA_MIN, min(ALPHA_MAX, al))
        elif bg is not None:
            log.warning("'bg' sai kieu: bo qua")
            cfg.corrupt = True
        po = d.get("port_override")
        if isinstance(po, str) and po:
            cfg.port_override = po
        elif po is not None:
            log.warning("'port_override' sai kieu: bo qua")
            cfg.corrupt = True
        return cfg

    def save(self) -> None:
        data = {
            "apps": {k: {"enabled": v.enabled, "sound": v.sound, "added_by_user": v.added_by_user}
                     for k, v in self.apps.items()},
            "bg": {"mode": self.bg.mode, "path": self.bg.path, "preset": self.bg.preset,
                   "color": self.bg.color, "alpha": self.bg.alpha},
            "port_override": self.port_override,
        }
        self.path.parent.mkdir(parents=True, exist_ok=True)
        tmp = self.path.with_name(self.path.name + ".tmp")
        try:
            with open(tmp, "w", encoding="utf-8") as f:
                json.dump(data, f, ensure_ascii=False, indent=1)
                f.flush()
                os.fsync(f.fileno())
            os.replace(tmp, self.path)
            self.corrupt = False
        except BaseException:
            try:
                os.unlink(tmp)
            except OSError:
                pass
            raise

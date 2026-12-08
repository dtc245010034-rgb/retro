"""Khoi dong cung may (~/.config/autostart/retro.desktop) va khoa chay mot ban (~/.config/retro/lock).
Duong dan tinh tu Path.home() moi lan goi, de test doi HOME sang thu muc tam."""
import fcntl
import os
from pathlib import Path

APP_DIR = Path(__file__).resolve().parent.parent  # pc_app/


def config_dir() -> Path:
    return Path.home() / ".config" / "retro"


def autostart_file() -> Path:
    return Path.home() / ".config" / "autostart" / "retro.desktop"


def desktop_text(run_sh: Path, extra_args: str = "", name: str = "Retro") -> str:
    p = str(run_sh)
    if any(c in p for c in " \t\"'\\$`"):  # Exec: boc nhay kep, thoat ky tu dac biet
        p = '"' + p.replace("\\", "\\\\").replace('"', '\\"').replace("$", "\\$").replace("`", "\\`") + '"'
    exec_line = p + (" " + extra_args if extra_args else "")
    return ("[Desktop Entry]\nType=Application\n"
            f"Name={name}\nComment=Dock thông báo Retro\n"
            f"Exec={exec_line}\nPath={APP_DIR}\nTerminal=false\nX-GNOME-Autostart-enabled=true\n")


def is_enabled() -> bool:
    return autostart_file().is_file()


def set_enabled(on: bool) -> None:
    f = autostart_file()
    if on:
        f.parent.mkdir(parents=True, exist_ok=True)
        tmp = f.with_name(f.name + ".tmp")
        tmp.write_text(desktop_text(APP_DIR / "run.sh", "--no-browser"), encoding="utf-8")
        os.replace(tmp, f)
    else:
        try:
            f.unlink()
        except FileNotFoundError:
            pass


class InstanceLock:
    """flock khong chan tren ~/.config/retro/lock. Tien trinh chet thi he dieu hanh tu nha khoa.
    Noi dung file: "<cong> <ma dang nhap>" de ban thu hai mo trinh duyet toi ban dang chay."""

    def __init__(self):
        self.path = config_dir() / "lock"
        self.fd = None

    def acquire(self) -> bool:
        self.path.parent.mkdir(parents=True, exist_ok=True)
        fd = os.open(self.path, os.O_RDWR | os.O_CREAT, 0o600)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            os.close(fd)
            return False
        self.fd = fd
        return True

    def publish(self, port: int, token: str) -> None:
        """Ghi cong va ma dang nhap con dung duoc (file 0600, chi chu may doc)."""
        if self.fd is None:
            return
        os.ftruncate(self.fd, 0)
        os.pwrite(self.fd, f"{port} {token}\n".encode(), 0)

    def read_running(self) -> tuple[int, str] | None:
        try:
            parts = self.path.read_text().split()
            return int(parts[0]), parts[1]
        except (OSError, ValueError, IndexError):
            return None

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


EXEC_RESERVED = set(" \t\n\"'\\><~|&;$*?#()`")


def exec_quote(path: str) -> str:
    """Quy tac Desktop Entry: co ky tu dac biet thi boc nhay kep; trong nhay kep thoat " ` $ bang backslash, roi moi backslash
    tang gap doi (lop thoat chuoi cua .desktop chay truoc; backslash goc thanh bon); % viet %%."""
    p = path.replace("%", "%%")
    if not any(c in EXEC_RESERVED for c in p):
        return p
    p = p.replace("\\", "\\\\\\\\")
    for c in '"`$':
        p = p.replace(c, "\\\\" + c)
    return '"' + p + '"'


def desktop_text(run_sh: Path, extra_args: str = "", name: str = "Retro", autostart: bool = True) -> str:
    exec_line = exec_quote(str(run_sh)) + (" " + extra_args if extra_args else "")
    t = ("[Desktop Entry]\nType=Application\n"
         f"Name={name}\nComment=Dock thông báo Retro\n"
         f"Exec={exec_line}\nPath={APP_DIR}\nTerminal=false\n")
    return t + ("X-GNOME-Autostart-enabled=true\n" if autostart else "Categories=Utility;\n")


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
    """flock khong chan tren ~/.config/retro/lock (chi de khoa). Tien trinh chet thi he dieu hanh tu nha khoa.
    Cong va ma dang nhap nam o file rieng ~/.config/retro/running, ghi nguyen tu (tmp + os.replace)."""

    def __init__(self):
        self.path = config_dir() / "lock"
        self.state = config_dir() / "running"
        self.fd = None

    def acquire(self) -> bool:
        self.path.parent.mkdir(parents=True, exist_ok=True)
        fd = os.open(self.path, os.O_RDWR | os.O_CREAT, 0o600)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            os.close(fd)
            return False
        os.fchmod(fd, 0o600)
        self.fd = fd
        try:
            self.state.unlink()  # trang thai cua ban da chet, khong de ban thu hai doc nham
        except FileNotFoundError:
            pass
        return True

    def publish(self, port: int, token: str) -> None:
        """Ghi cong va ma dang nhap con dung duoc (0600 ngay tu khi tao, doi ten nguyen tu)."""
        if self.fd is None:
            return
        tmp = self.state.with_name(self.state.name + ".tmp")
        try:
            try:
                tmp.unlink()
            except FileNotFoundError:
                pass
            fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
            with os.fdopen(fd, "w") as f:
                f.write(f"{port} {token}\n")
            os.replace(tmp, self.state)
        except OSError:
            try:
                tmp.unlink()
            except OSError:
                pass
            raise

    def read_running(self) -> tuple[int, str] | None:
        try:
            parts = self.state.read_text().split()
            return int(parts[0]), parts[1]
        except (OSError, ValueError, IndexError):
            return None


if __name__ == "__main__":  # install.sh: python -m retro.autostart launcher > retro.desktop
    import sys
    if sys.argv[1:] == ["launcher"]:
        sys.stdout.write(desktop_text(APP_DIR / "run.sh", autostart=False))
    else:
        sys.exit(2)

import argparse
import asyncio
import logging
import secrets
import sys
import webbrowser

from .autostart import InstanceLock, config_dir
from .config import Config
from .link import Link, find_dock_port
from .notif import Filter, NotifyMonitor, Sender
from .web import make_app, start_server


async def amain(args, lock):
    cfg = Config.load(config_dir() / "config.json")
    link = Link(lambda: cfg.port_override or find_dock_port())
    token = secrets.token_urlsafe(32)
    filt = Filter(cfg)
    sender = Sender(link, filt.allows)
    box = {}

    def rotate():
        """Ma dang nhap moi sau moi lan dung, ghi vao file khoa cho ban chay thu hai."""
        t = secrets.token_urlsafe(32)
        lock.publish(box["port"], t)
        return t
    runner, port = await start_server(make_app(link, cfg, token, filt, sender, rotate))
    box["port"] = port
    try:
        lock.publish(port, token)
    except OSError as e:
        logging.getLogger("retro").warning("khong ghi duoc trang thai chay (%s)", type(e).__name__)
    url = f"http://127.0.0.1:{port}/?t={token}"
    if args.no_browser:
        print(f"Retro đang chạy ở cổng {port}.", flush=True)
    else:
        print(f"Retro: http://127.0.0.1:{port}/", flush=True)
        if not webbrowser.open(url):
            print(f"Mở thủ công: {url}", file=sys.stderr, flush=True)
    task = asyncio.create_task(link.run())

    async def on_note(app, summary, body):
        n = filt.decide(app, summary, body)
        if n:
            sender.submit(n)

    async def monitor():
        while True:
            try:
                await NotifyMonitor().run(on_note)
            except asyncio.CancelledError:
                raise
            except Exception as e:
                logging.getLogger("retro").warning("D-Bus loi (%s), thu lai sau 5 s", type(e).__name__)
            await asyncio.sleep(5)
    mon = asyncio.create_task(monitor())
    try:
        await task
    finally:
        mon.cancel()
        await sender.close()
        await runner.cleanup()


def main():
    ap = argparse.ArgumentParser(prog="retro")
    ap.add_argument("--no-browser", action="store_true")
    args = ap.parse_args()
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(name)s %(message)s")
    lock = InstanceLock()
    if not lock.acquire():
        r = lock.read_running()
        if r is None:
            print("Retro đang chạy.", flush=True)
        else:
            print(f"Retro đang chạy, mở: http://127.0.0.1:{r[0]}/", flush=True)
            if not args.no_browser:
                u = f"http://127.0.0.1:{r[0]}/?t={r[1]}"
                if not webbrowser.open(u):
                    print(f"Mở thủ công: {u}", file=sys.stderr, flush=True)
        sys.exit(0)
    try:
        asyncio.run(amain(args, lock))
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()

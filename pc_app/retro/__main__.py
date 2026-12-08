import argparse
import asyncio
import logging
import secrets
import webbrowser
from pathlib import Path

from .config import Config
from .link import Link, find_dock_port
from .notif import Filter, NotifyMonitor, Sender
from .web import make_app, start_server


async def amain(args):
    cfg = Config.load(Path.home() / ".config" / "retro" / "config.json")
    link = Link(lambda: cfg.port_override or find_dock_port())
    token = secrets.token_urlsafe(32)
    filt = Filter(cfg)
    sender = Sender(link, filt.allows)
    runner, port = await start_server(make_app(link, cfg, token, filt, sender))
    url = f"http://127.0.0.1:{port}/?t={token}"
    print(f"Retro: {url}", flush=True)
    if not args.no_browser:
        webbrowser.open(url)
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
    try:
        asyncio.run(amain(args))
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()

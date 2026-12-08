import argparse
import asyncio
import logging
import secrets
import webbrowser
from pathlib import Path

from .config import Config
from .link import Link, find_dock_port
from .web import make_app, start_server


async def amain(args):
    cfg = Config.load(Path.home() / ".config" / "retro" / "config.json")
    link = Link(lambda: cfg.port_override or find_dock_port())
    token = secrets.token_urlsafe(32)
    runner, port = await start_server(make_app(link, cfg, token))
    url = f"http://127.0.0.1:{port}/?t={token}"
    print(f"Retro: {url}", flush=True)
    if not args.no_browser:
        webbrowser.open(url)
    task = asyncio.create_task(link.run())
    try:
        await task
    finally:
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

"""Serve the candidate on loopback with a correct WebAssembly content type."""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import argparse
import webbrowser


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", default=0, type=int)
    parser.add_argument("--open", action="store_true", dest="browse")
    args = parser.parse_args()
    directory = Path(__file__).resolve().parent
    SimpleHTTPRequestHandler.extensions_map[".wasm"] = "application/wasm"
    with ThreadingHTTPServer(("127.0.0.1",args.port), partial(SimpleHTTPRequestHandler,directory=directory)) as server:
        url = f"http://127.0.0.1:{server.server_port}/"
        print(f"ZX Studio · {url}", flush=True)
        if args.browse:
            webbrowser.open(url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            return


if __name__ == "__main__":
    main()

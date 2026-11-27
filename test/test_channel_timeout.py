from contextlib import contextmanager
from pathlib import Path
import select
import socket
import subprocess
import sys
import threading
import time

from amqp import Component, get_config


@contextmanager
def quiet_broker(host, port):
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        listener.listen()
        quiet = threading.Event()
        stop = threading.Event()

        def relay():
            with listener.accept()[0] as client, socket.create_connection((host, port)) as broker:
                while not stop.is_set():
                    readable, _, _ = select.select([client, broker], [], [], 0.1)
                    for source in readable:
                        data = source.recv(65536)
                        if not data:
                            return
                        if source is client:
                            broker.sendall(data)
                        elif not quiet.is_set():
                            client.sendall(data)

        worker = threading.Thread(target=relay, daemon=True)
        worker.start()
        try:
            yield listener.getsockname()[1], quiet
        finally:
            stop.set()
            worker.join(timeout=2)


def check_channel_timeout():
    config = get_config(None, None, None, None, None, False)
    client = Component("PinkRabbitMQ")

    def connect(host, port):
        assert client.call_proc(
            "Connect", host, port, config["login"], config["pswd"], config["vhost"], 0, False, 1
        )

    with quiet_broker(config["host"], config["port"]) as (proxy_port, quiet):
        connect("127.0.0.1", proxy_port)
        quiet.set()
        started = time.monotonic()
        try:
            client.call_func("BasicConsume", "unused", "", False, False, 0, None)
        except RuntimeError as error:
            assert "AMQP channel open timeout" in str(error)
        else:
            raise AssertionError("BasicConsume returned without a channel-open response")
        assert 0.8 <= time.monotonic() - started < 5

    # Confirm that a timed-out transport can be replaced on the same object.
    connect(config["host"], config["port"])
    del client


def test_channel_open_timeout():
    # A regression must fail the test instead of hanging the pytest process.
    subprocess.run([sys.executable, str(Path(__file__).resolve())], check=True, timeout=20)


if __name__ == "__main__":
    check_channel_timeout()

"""Firefox ailesini uzaktan kullanmak için küçük Marionette istemcisi."""
import json
import socket
import time


def wait(condition, seconds=15):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.1)
    return False


class Marionette:
    def __init__(self, port):
        assert wait(lambda: self.connect(port), 30), "tarayıcı açılmadı"
        self.n = 0
        self.read()

    def connect(self, port):
        try:
            self.s = socket.create_connection(("127.0.0.1", port), 1)
            self.s.settimeout(30)
            return True
        except OSError:
            return False

    def read(self):
        size = b""
        while not size.endswith(b":"):
            size += self.s.recv(1)
        data = b""
        while len(data) < int(size[:-1]):
            data += self.s.recv(65536)
        return json.loads(data)

    def call(self, name, **params):
        self.n += 1
        data = json.dumps([0, self.n, name, params]).encode()
        self.s.sendall(str(len(data)).encode() + b":" + data)
        _, _, error, result = self.read()
        if error:
            raise RuntimeError(error)
        return result

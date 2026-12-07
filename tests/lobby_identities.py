"""Run against a local test server backed by a disposable MariaDB database."""

import argparse
import socket
import struct
import uuid

HEADER = struct.Struct("!BH")


def read_exact(stream, size):
    data = stream.read(size)
    if len(data) != size:
        raise RuntimeError("The server closed the connection")
    return data


def receive(stream, expected):
    for _ in range(20):
        code, length = HEADER.unpack(read_exact(stream, HEADER.size))
        body = read_exact(stream, length)
        if code == expected:
            return body
    raise RuntimeError(f"No response of type {expected:#x}")


def send(sock, code, body):
    sock.sendall(HEADER.pack(code, len(body)) + body)


def log_in(sock, stream, nickname):
    send(sock, 0x10, nickname + b"\0")
    body = receive(stream, 0x11)
    assert body[:-8] == nickname + b"\0"
    _, user_id = struct.unpack("!II", body[-8:])
    assert user_id > 0
    return user_id


def wait_for_room(stream, room_name):
    for _ in range(20):
        rooms = receive(stream, 0x21)
        offset = 1
        for _ in range(rooms[0]):
            end = rooms.index(0, offset + 1)
            if rooms[offset + 1:end] == room_name:
                return rooms[offset]
            offset = end + 3
    raise AssertionError("The connected player missed the room broadcast")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8080)
    args = parser.parse_args()
    address = ("127.0.0.1", args.port)
    suffix = uuid.uuid4().hex[:10].encode()
    first_name = b"identity_first_" + suffix
    second_name = "身份测试_".encode("utf-8") + suffix
    room_name = b"identity_room_" + suffix

    with socket.create_connection(address, timeout=4) as first, first.makefile("rb") as first_stream:
        first_id = log_in(first, first_stream, first_name)
        with socket.create_connection(address, timeout=4) as second, second.makefile("rb") as second_stream:
            second_id = log_in(second, second_stream, second_name)
            assert first_id != second_id, "New players shared an identity"
            send(second, 0x20, room_name + b"\0\x02")
            wait_for_room(first_stream, room_name)
            wait_for_room(second_stream, room_name)

    with socket.create_connection(address, timeout=4) as returning, returning.makefile("rb") as stream:
        assert log_in(returning, stream, first_name) == first_id, "The stored identity changed on reconnect"
    print("New players have distinct persistent identities and both receive the room update.")


if __name__ == "__main__":
    main()

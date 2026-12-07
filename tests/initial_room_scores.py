"""Check starting and retained match scores against a local disposable test server."""

import argparse
from contextlib import ExitStack
import socket
import struct
import uuid

from lobby_identities import HEADER, log_in, read_exact, receive, send, wait_for_room


def opening(stream):
    roster = receive(stream, 0x30)
    names = {}
    offset = 1
    for _ in range(roster[0]):
        end = roster.index(0, offset + 1)
        names[roster[offset]] = roster[offset + 1:end]
        offset = end + 1

    code, size = HEADER.unpack(read_exact(stream, HEADER.size))
    assert code == 0x33, f"Expected initial scores immediately after GAME_ON, got {code:#x}"
    points = scores_by_name(read_exact(stream, size), names)
    code, size = HEADER.unpack(read_exact(stream, HEADER.size))
    assert code == 0x31 and read_exact(stream, size)[0] > 0, "Expected the initial map after the scores"
    return names, points


def scores_by_name(body, names):
    scores = {names[player]: score for player, score in struct.iter_unpack("!BI", body[1:])}
    assert body[0] == len(scores) == len(names) == 2
    return scores


def join(peer, room_id):
    sock, stream = peer
    send(sock, 0x22, bytes([room_id]))
    assert receive(stream, 0x23) == bytes([room_id, 1])


def verify_start(peers, expected):
    rosters = []
    for _, stream in peers.values():
        names, points = opening(stream)
        assert points == expected, (points, expected)
        rosters.append(names)
    assert rosters[0] == rosters[1]
    return rosters[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8080)
    args = parser.parse_args()
    address = ("127.0.0.1", args.port)
    suffix = uuid.uuid4().hex[:10].encode()
    names = [b"score_a_" + suffix, b"score_b_" + suffix]
    room_name = b"scores_" + suffix
    with ExitStack() as stack:
        peers = {}
        for name in names:
            sock = stack.enter_context(socket.create_connection(address, timeout=20))
            stream = stack.enter_context(sock.makefile("rb"))
            user = log_in(sock, stream, name)
            udp = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
            udp.settimeout(3)
            udp.connect((address[0], args.port + 1))
            handshake = struct.pack("!I", user) + b"handshake\0"
            packet = HEADER.pack(0x12, len(handshake)) + handshake
            udp.send(packet)
            assert udp.recv(256) == packet
            peers[name] = sock, stream

        host, host_stream = peers[names[0]]
        send(host, 0x20, room_name + b"\0\x02")
        room_id = wait_for_room(host_stream, room_name)
        for peer in peers.values():
            join(peer, room_id)
        zeros = dict.fromkeys(names, 0)
        roster = verify_start(peers, zeros)

        # At a cardinal spawn angle the first shot travels straight until it
        # hits the other tank or rebounds into its stationary shooter.
        send(host, 0x40, bytes([4, 1]))
        points = [scores_by_name(receive(stream, 0x33), roster) for _, stream in peers.values()]
        assert points[0] == points[1] and sorted(points[0].values()) == [0, 1]
        winner = max(points[0], key=points[0].get)
        loser = min(points[0], key=points[0].get)

        for leaving, staying, expected in ((loser, winner, points[0]), (winner, loser, zeros)):
            send(peers[leaving][0], 0x24, b"quit\0")
            assert receive(peers[staying][1], 0x34) == b"off\0"
            join(peers[leaving], room_id)
            verify_start(peers, expected)
    print("Both peers received initial, retained, and reset room scores before the opening map.")


if __name__ == "__main__":
    main()

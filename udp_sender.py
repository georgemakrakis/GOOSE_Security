#!/usr/bin/python

import socket
import time
import os
from typing import Tuple


def create_udp_socket(bind_addr: Tuple[str, int]) -> socket.socket:
    """
    Create and optionally bind a UDP socket.

    :param bind_addr: Optional (IP, port) to bind the socket to
    :return: Configured UDP socket
    """
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    if bind_addr is not None:
        sock.bind(bind_addr)
    return sock


def send_cross_traffic(
    sock: socket.socket,
    destinations: Tuple[Tuple[str, int], Tuple[str, int]],
    payload: bytes,
    total_packets: int,
    send_interval: float
) -> None:
    """
    Send UDP cross traffic by alternating packets between two destinations.

    :param sock: UDP socket
    :param destinations: Two (IP, port) destination tuples
    :param payload: UDP payload
    :param total_packets: Total number of packets to send
    :param send_interval: Time in seconds between packets
    """
    dest_a, dest_b = destinations

    for i in range(total_packets):
        destination = dest_a if i % 2 == 0 else dest_b
        sock.sendto(payload, destination)
        time.sleep(send_interval)


def main() -> None:

    destinations = (
        ("192.168.0.3", 5000),
        ("192.168.0.5", 5000),
    )

    packet_size = 207          # bytes
    # total_packets = 10000
    total_packets = 100000000000000000000000000000
    send_interval = 0.01      # seconds (10 ms)

    address_port_bind = ("192.168.0.2", 2727)
    sock = create_udp_socket(address_port_bind)
    payload = b"A" * packet_size

    print(
        f"Sending {packet_size}-byte UDP packets as cross traffic "
        f"to {destinations[0]} and {destinations[1]}"
    )

    try:
        send_cross_traffic(
            sock=sock,
            destinations=destinations,
            payload=payload,
            total_packets=total_packets,
            send_interval=send_interval,
        )
    finally:
        sock.close()


if __name__ == "__main__":
    main()

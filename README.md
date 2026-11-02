# ft_ping

A reimplementation of `ping` from inetutils-2.0, written in C for the 42 curriculum.
It sends ICMP echo requests to an IPv4 address or hostname and prints round-trip statistics.

## Build

```bash
make
```

The binary is `./ft_ping`, objects go to `build/`.

| Target | Effect |
|---|---|
| `make` / `make all` | build `ft_ping` |
| `make clean` | remove `build/` |
| `make fclean` | remove `build/` and `ft_ping` |
| `make re` | `fclean` then `all` |
| `make debug` | build with `-DDEBUG`, ASan and UBSan (see below) |
| `make test` | build and run the unit tests (`ft_ping_tests`) |
| `make ttltest` | build with packets sent at TTL 1 (see below) |
| `make setcap` | grant `CAP_NET_RAW` to the binary with `sudo setcap` |
| `make help` | list the targets |

## Run

A raw socket needs `CAP_NET_RAW`. Either run as root, or grant the capability once:

```bash
sudo ./ft_ping 127.0.0.1
# or
make setcap
./ft_ping 127.0.0.1
```

```
$ sudo ./ft_ping localhost
PING localhost (127.0.0.1): 56 data bytes
64 bytes from 127.0.0.1: icmp_seq=0 ttl=64 time=0.061 ms
64 bytes from 127.0.0.1: icmp_seq=1 ttl=64 time=0.067 ms
64 bytes from 127.0.0.1: icmp_seq=2 ttl=64 time=0.066 ms
^C--- localhost ping statistics ---
3 packets transmitted, 3 packets received, 0% packet loss
round-trip min/avg/max/stddev = 0.061/0.065/0.067/0.003 ms
```

Ctrl-C stops the loop and prints the statistics.
No blank line precedes them, so `^C` shares the line with the header.
The host name shown is the canonical name from DNS.
Duplicate replies are marked `(DUP!)` and counted as `+N duplicates`.

## Options

| Option | Effect |
|---|---|
| `-v` | verbose: add the identifier to the PING line (`, id 0x03a5 = 933`) and dump the quoted IP and ICMP headers for each ICMP error |
| `-h`, `-?` | print the usage on stdout, no root needed |

ICMP errors about our own packets (time exceeded, destination unreachable) are printed without `-v`, like inetutils: `92 bytes from 172.18.80.1: Time to live exceeded`.

Targets are IPv4 addresses or hostnames, resolved with `getaddrinfo` (`AF_INET`). No other option exists.

Error messages:

| Message | Exit |
|---|---|
| `ping: unknown host` | 1 |
| `ping: Lacking privilege for icmp socket.` | 1 |
| `ping: missing host operand`, or an unknown option, then `Try './ft_ping -?' for more information.` | 64 |

Exit status:

| Code | Meaning |
|---|---|
| 0 | at least one reply received |
| 1 | no reply, unknown host, no privilege, or send failure |
| 64 | usage error (inetutils' EX_USAGE) |

## Debug mode

```bash
make debug
```

This builds with `-DDEBUG -g3 -O0` plus AddressSanitizer and UndefinedBehaviorSanitizer.
With `-DDEBUG`:

- trace lines go to stderr as `[DEBUG] function:line: message`, with a red tag, e.g. `[DEBUG] send_echo_request:45: sending seq=0`
- every received packet is dumped in hex: `Received 84 bytes:` then the bytes

Without `-DDEBUG`, the macros `PING_DEBUG(...)` and `PING_PRINT_BYTES(buf, len)` in `include/ft_ping.h` expand to nothing, so the traces are not in the binary.

A flags stamp (`build/.flags`) rebuilds every object when the flags change. Switching between `make`, `make debug` and `make ttltest` always gives the right binary.

## Testing a TTL expiry

```bash
make ttltest
sudo ./ft_ping 8.8.8.8
```

`make ttltest` builds with `-DTTL_TEST`. Packets leave with TTL=1 and the first router answers. The message shows without `-v`:

```
92 bytes from 172.18.80.1: Time to live exceeded
```

Run `make` afterwards to get the normal binary back.

## How it works

- Options are parsed before the socket is opened.
- The socket is `socket(AF_INET, SOCK_RAW, IPPROTO_ICMP)`. It receives every ICMP packet that reaches the host, not only replies to us.
- A reply is recognised by type 0 and identifier `getpid() & 0xFFFF`.
- A bad checksum is reported on stderr (`checksum mismatch from ...`) but the reply still counts, like inetutils.
- An ICMP error is shown only if it quotes one of our echo requests: destination and protocol in the quoted IP header, type 8 and our identifier in the 8 bytes after it. RFC 792 guarantees those 8 bytes, so nothing more is required.
- On loopback, our own echo requests (type 8) come back on the same socket and are ignored.
- The send time (`CLOCK_MONOTONIC`) is stored in the 56-byte payload. The reply echoes it back, so the RTT is the current time minus the stored time, with no table of pending packets.
- A reply whose payload is too short or whose timestamp is invalid is printed without `time=` and does not stop the run.
- The first packet is sent immediately. Then `setitimer` raises SIGALRM every second to trigger the next send.
- SIGINT and SIGALRM stay blocked and are only let through inside `pselect`, so a signal never lands between checking the flags and starting to wait.
- They are also let through briefly after each handled packet: when the socket is already readable, `pselect` returns without delivering a pending signal, so under constant ICMP traffic Ctrl-C would otherwise be ignored.
- SIGINT sets a flag that ends the loop, then the statistics are printed.

## Source files

| File | Content |
|---|---|
| `src/main.c` | send/receive loop |
| `src/parser.c` | option parsing, DNS resolution |
| `src/datagram.c` | socket creation, send, wait, receive |
| `src/packet.c` | pure functions: checksum, echo request build, packet classification, RTT |
| `src/stats.c` | counters, duplicates, average, stddev, loss |
| `src/signal.c` | SIGINT and SIGALRM handlers, 1 s timer |
| `src/utils.c` | all the output: reply lines, errors, final statistics, debug helpers |
| `include/ft_ping.h` | types, constants, prototypes, debug macros |
| `tests/` | unit tests, run by `make test` |

## References

- RFC 792 (ICMP)
- inetutils-2.0 `ping`
- `man 7 raw`, `man 7 icmp`

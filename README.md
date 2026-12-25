# ft_ping

English | [Français](README.fr.md)

A C reimplementation of the `ping` command of inetutils-2.0, which sends ICMP echo requests to an IPv4 address or hostname and prints round-trip statistics.

## Context

This is a project from the 42 curriculum. It is a command-line program that runs until Ctrl-C, then prints the statistics.

## How it works

The program opens a raw ICMP socket and builds each echo request itself, including the Internet checksum. The first request leaves immediately, then a `SIGALRM` timer triggers one per second. A single loop waits in `pselect` for either a packet or a signal. `SIGINT` and `SIGALRM` are blocked outside the wait, so they cannot arrive between the flag check and the start of the wait. The one exception is a short unblock after each received packet, because `pselect` does not deliver pending signals when the socket is already readable.

A raw socket receives all the ICMP traffic of the host, so each packet is filtered. A reply is accepted if it carries the process identifier. An ICMP error, such as "Time to live exceeded", is shown only if it quotes one of the program's own requests.

The send time is written in the 56-byte payload and comes back in the reply, so the round-trip time needs no table of pending requests. Duplicate replies are detected with one bit per sequence number. The average and standard deviation are computed from a running sum and sum of squares.

## Dependencies

- Linux, with root or the `CAP_NET_RAW` capability to run
- A C compiler available as `cc`
- `make`
- The math library (`libm`)
- `sudo` and `setcap` for `make setcap`

## Build and usage

```sh
make
```

`make clean` removes `build/`, `make fclean` also removes the executables, and `make re` rebuilds from scratch.

```
./ft_ping [-v] [-h | -?] <destination>
```

`-h` and `-?` print the help, without any privilege.

```sh
./ft_ping -h
```

Ping the local host. Each reply prints a line such as `64 bytes from 127.0.0.1: icmp_seq=0 ttl=64 time=0.061 ms`.

```sh
sudo ./ft_ping 127.0.0.1
```

With `-v`, the first line also shows the identifier, and ICMP errors come with a dump of the quoted headers.

```sh
sudo ./ft_ping -v localhost
```

To run without `sudo` afterwards, grant the capability to the binary. A rebuilt binary needs it again.

```sh
make setcap
./ft_ping 127.0.0.1
```

After a ping, the exit status is 0 if at least one reply arrived and 1 if none did. A usage error exits with 64, and a setup, send or receive failure with 1.

Build and run the unit tests of the packet, statistics and output functions. They need no privilege.

```sh
make test
```

`make debug` adds debug traces, AddressSanitizer and UndefinedBehaviorSanitizer. `make ttltest` builds a binary that sends packets with a TTL of 1, so that the first router answers with "Time to live exceeded".

```sh
make ttltest
sudo ./ft_ping 8.8.8.8
```

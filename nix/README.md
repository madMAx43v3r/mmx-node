# MMX on NixOS

The flake builds the C++ MMX node in CMake `Release` mode from the pinned
`v1.5.3` source and its submodules. It targets x86-64 Linux, includes the
local web GUI, and builds with OpenCL support. The Qt desktop launcher and
CUDA are disabled in this server build.

The release includes a backport of the WebAPI byte decoder. Both
`/transaction/validate` and `/transaction/broadcast` accept hex strings or
arrays of bytes for WebData `payload` and Binary `binary` and `constant`.
The public WebData response uses uppercase hex. VM arguments keep their
original JSON types. When updating the pinned version, remove the backport
once the upstream release contains the decoder and run `test_webapi_bytes`.

| Profile | Services |
| --- | --- |
| `private` | MMX with its upstream node defaults. Its local GUI and API use port 11380. |
| `public-rpc` | MMX with the upstream `config/server/` profile and node-only settings, behind the Node.js balancer on HTTP port 80. |
| `public-seed` | MMX with upstream node settings and a 500-connection peer limit on TCP 11337. |

Public RPC clients use paths such as `/node/info`. The balancer adds `/wapi/` only
when forwarding to the local MMX listener. Configure TLS on the gateway.

The MMX service uses a soft and hard open-file limit of 65,536 in all
profiles. The public `mmx-rpc` service uses the same limit.

## Share one RPC list across hosts

For `#public-rpc`, edit [rpc-remotes.json](rpc-remotes.json) and redeploy
the same revision to every host. The list includes both Warsaw gateways and
Singapore. Each `url` selects a specific gateway. The `host` sets the HTTP Host
header and TLS server name to `rpc.mmx.network` for both checks and requests.
Using the public name as the URL would let latency-based DNS choose the peer.

When importing the module, you can instead set `services.mmx-node.rpcRemotes`
to a list of `{ url, host }` entries or URL strings. All remote URLs must use
HTTPS and omit `/wapi`. The balancer proxies requests without redirecting clients.
Use `[]` for local MMX only. `/server/status` lists backend URLs and counters.

Gateways must preserve the `x-hop-count` request header. The first forward
sets it to `1`, the second sets it to `2`, and a balancer receiving `2` or
higher must use local MMX, even if it returns 503.

Every 3 seconds the balancer requests `/node/info` with `x-health-check: true`
to check each node directly. Gateways must also preserve that request header and
the `x-mmx-rpc-id` response header. A matching instance ID removes the local
alias even during sync (HTTP 503). Unreachable URLs stay in the list for retry.
The balancer favors low latency and fewer requests in the last 500 ms. While
local MMX syncs, a healthy peer can serve ordinary requests.

Forwarding and health checks share a keep-alive pool of at most 10 connections
per remote gateway. Excess requests queue rather than opening an eleventh
connection. Pools grow on demand and retire peer sockets after 4 idle seconds,
ahead of the gateways' observed 5-second cutoff. The 3-second health checks
keep one connection warm.

## Deploy

Deploy the `public-rpc` configuration to a GhostRack NixOS instance:

```bash
ghost nixos deploy "$INSTANCE_ID" \
  --flake-ref 'github:madMAx43v3r/mmx-node/master#public-rpc'
```

This configuration imports GhostRack's guest module, which keeps the
deployment agent and platform-managed networking in the generation.
TLS terminates at the gateway. The guest listens on `0.0.0.0:80` and its
firewall permits TCP 80. Restrict access to the gateway before deployment:
do not expose the guest HTTP listener or its mapped port to the public internet.

Deploy the `public-seed` configuration to a GhostRack NixOS instance:

```bash
ghost nixos deploy "$INSTANCE_ID" \
  --flake-ref 'github:madMAx43v3r/mmx-node/master#public-seed'
```

MMX peers connect directly over TCP 11337. The instance's public IP must
accept connections on that port.

The standalone `private` configuration assumes UEFI, an ext4 root
filesystem labeled `nixos`, and a FAT EFI partition labeled `EFI`.
Use it directly on a machine with that layout, or adapt [host.nix](host.nix).

```bash
nixos-rebuild build --flake .#private
sudo nixos-rebuild switch --flake .#private
```

You can also import `mmx-node.nixosModules.private`,
`mmx-node.nixosModules.public-rpc`, or `mmx-node.nixosModules.public-seed` into an
existing NixOS host configuration to keep that host's hardware, networking,
users, and `system.stateVersion`.

## Database state

The mainnet database lives in `/var/lib/mmx/mainnet/db`. NixOS creates the
persistent `/var/lib/mmx` state directory on first start. Rebuilding or
switching the system preserves it. A fresh state directory syncs from
genesis.

To move an existing installation, stop MMX on the source and destination
before taking a copy. Restore the state under `/var/lib/mmx` and make it
owned by the destination's `mmx` user and group before starting the service.
Treat the private profile's state directory as sensitive. It can contain
wallet information and the local login password.

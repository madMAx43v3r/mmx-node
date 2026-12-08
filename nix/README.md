# MMX on NixOS

The flake builds the C++ MMX node in CMake `Release` mode from the pinned
`v1.5.3` source and its submodules. It targets x86-64 Linux, includes the
local web GUI, and builds with OpenCL support. The Qt desktop launcher and
CUDA are disabled in this server build.

| Profile | Services |
| --- | --- |
| `private` | MMX with its upstream node defaults. Its local GUI and API use port 11380. |
| `public-rpc` | MMX with the upstream `config/server/` profile and node-only settings, behind NGINX on plain HTTP port 80. |
| `public-seed` | MMX with upstream node settings and a 500-connection peer limit on TCP 11337. |

Public RPC clients use paths such as `/node/info`. NGINX forwards them
under `/wapi/` on the MMX loopback listener. Configure TLS on the gateway.
MMX returns HTTP 503 on the public RPC while it is catching up with mainnet.

The MMX service uses a soft and hard open-file limit of 65,536 in all
profiles. The public RPC's NGINX service uses the same limit.

## Deploy

Deploy the `public-rpc` configuration to a GhostRack NixOS instance:

```bash
ghost nixos deploy "$INSTANCE_ID" \
  --flake-ref 'github:madMAx43v3r/mmx-node/master#public-rpc'
```

This configuration imports GhostRack's guest module, which keeps the
deployment agent and platform-managed networking in the generation.
Route the gateway HTTP proxy to guest port 80. For a Shared IP instance,
select the public port mapped to guest port 80. TLS terminates at the gateway.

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

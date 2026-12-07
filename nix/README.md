# MMX on NixOS

The flake builds the C++ MMX node in CMake `Release` mode from the pinned
`v1.5.3` source and its submodules. It targets x86-64 Linux, includes the
local web GUI, and builds with OpenCL support. The Qt desktop launcher and
CUDA are disabled in this server build.

| Profile | Services |
| --- | --- |
| `private` | MMX with its upstream node defaults. Its local GUI and API use port 11380. |
| `public-rpc` | MMX with the upstream `config/server/` profile and node-only settings, behind NGINX on plain HTTP port 80. |

Public RPC clients use paths such as `/node/info`. NGINX forwards them
under `/wapi/` on the MMX loopback listener. Configure TLS on the gateway.
MMX returns HTTP 503 on the public RPC while it is catching up with mainnet.

## Deploy

On an existing NixOS host, add this flake as an input and import
`mmx-node.nixosModules.private` or `mmx-node.nixosModules.public-rpc` in the
host's configuration. Keep that host's hardware configuration, networking,
users, and `system.stateVersion`.

The two standalone configurations assume UEFI, an ext4 root filesystem
labeled `nixos`, and a FAT EFI partition labeled `EFI`. Use them directly
on a machine with that layout, or adapt [host.nix](host.nix) to the target.

```bash
nixos-rebuild build --flake .#private
sudo nixos-rebuild switch --flake .#private
```

Use `public-rpc` in place of `private` to deploy the public profile. The
`mmx-node` service stores its chain, local configuration, and generated
login under `/var/lib/mmx`.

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
